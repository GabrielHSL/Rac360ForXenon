#include "xdk_game_host.h"
#include "xdk_log.h"
#include "xdk_guest_mem.h"
#include "xdk_disc_io.h"
#include "xdk_draw_bridge.h"
#include "xdk_fs.h"
#include "xdk_decomp_bridge.h"
#include "xdk_decomp_hw.h"
#include "xdk_textdb.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

namespace xdkgame {

static Config g_cfg;
static Status g_status;
static bool g_inited = false;
static void* g_guest_ram = NULL;
static uint32_t g_guest_ram_size = 32 * 1024 * 1024;

static void add_module(const char* name, unsigned int addr, unsigned int size, bool loaded) {
    if (g_status.module_count >= 8) return;
    ModuleInfo& m = g_status.modules[g_status.module_count++];
    memset(&m, 0, sizeof(m));
    strncpy(m.name, name ? name : "?", sizeof(m.name)-1);
    m.guest_addr = addr; m.size = size; m.loaded = loaded;
}

static void set_state(int s) { g_status.boot_state = s; }

static bool file_exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

static bool has_movies(const Config& cfg) {
    /* Real PAL opening movies packaged by tools/prepare_xdk_movies.py */
    (void)cfg;
    return file_exists("game:\\movies\\start_movies_alt_0.omv") ||
           file_exists("game:\\movies\\start_movies_alt_0.pss");
}

static bool has_level_data(const Config& cfg, int level) {
    char p[256];
    sprintf(p, "%s\\level_%02d\\manifest.json", cfg.game_root ? cfg.game_root : "game:\\rac1\\pal", level);
    if (file_exists(p)) return true;
    sprintf(p, "%s\\level_%02d\\terrain.glb", cfg.game_root ? cfg.game_root : "game:\\rac1\\pal", level);
    return file_exists(p);
}

static bool read_system_cnf_boot(const char* cnf_path, char* out, int outsz) {
    if (!out || outsz <= 0) return false; out[0]=0;
    FILE* f = fopen(cnf_path, "rb"); if (!f) return false;
    char buf[512]; size_t n = fread(buf,1,sizeof(buf)-1,f); fclose(f); buf[n]=0;
    /* look for BOOT2 = cdrom0:\SCES_509.16;1 */
    char* p = strstr(buf, "BOOT2"); if (!p) p = strstr(buf, "BOOT"); if (!p) return false;
    char* colon = strchr(p, '\\'); if (!colon) colon = strchr(p, ':');
    if (!colon) return false;
    /* find file name after last backslash/colon */
    char* name = colon;
    for (char* q=colon; *q && *q!=';' && *q!='\r' && *q!='\n'; q++) { if (*q=='\\' || *q==':') name = q+1; }
    int i=0; while (name[i] && name[i]!=';' && name[i]!='\r' && name[i]!='\n' && i < outsz-1) { out[i]=name[i]; i++; }
    out[i]=0;
    return i>0;
}

static void probe_game_data(const Config& cfg) {
    /* Report presence of key data needed for original boot/title runtime. */
    const char* root = cfg.game_root ? cfg.game_root : "game:\\rac1\\pal";
    char p[256]; char msg[256];
    sprintf(p, "%s\\level_00\\manifest.json", root);
    sprintf(msg, "xdkgame: level_00 manifest: %s", file_exists(p) ? "yes" : "no");
    xdklog::write(msg);
    sprintf(p, "%s\\level_00\\terrain.glb", root);
    sprintf(msg, "xdkgame: level_00 terrain: %s", file_exists(p) ? "yes" : "no");
    xdklog::write(msg);
    sprintf(p, "game:\\movies\\start_movies_alt_0.omv");
    sprintf(msg, "xdkgame: intro movie0: %s", file_exists(p) ? "yes" : "no");
    xdklog::write(msg);
    {
        char bootname[64]; bootname[0]=0;
        const char* cnfs[] = {"game:\\rac1\\pal\\SYSTEM.CNF","game:\\rac1\\pal\\boot\\SYSTEM.CNF","game:\\iso_data\\rac1\\SYSTEM.CNF",NULL};
        for(int i=0; cnfs[i]; i++) { if (read_system_cnf_boot(cnfs[i], bootname, sizeof(bootname))) { sprintf(msg, "xdkgame: SYSTEM.CNF boot=%s", bootname); xdklog::write(msg); break; } }
    }
    /* Original game runtime inputs (future): boot elf/overlays/wad extracted data */
    sprintf(p, "game:\\rac1\\pal\\boot.bin");
    sprintf(msg, "xdkgame: boot.bin: %s", file_exists(p) ? "yes" : "no");
    xdklog::write(msg);
    sprintf(p, "game:\\rac1\\pal\\wad\\manifest.json");
    sprintf(msg, "xdkgame: wad manifest: %s", file_exists(p) ? "yes" : "no");
    xdklog::write(msg);
}

bool init(const Config& cfg) {
    g_cfg = cfg;
    memset(&g_status, 0, sizeof(g_status));
    g_status.current_level = -1;
    g_status.boot_state = BOOT_INIT;
    g_inited = true;

    char msg[256];
    sprintf(msg, "xdkgame: init root=%s region=%s boot=%d",
            g_cfg.game_root ? g_cfg.game_root : "(null)",
            g_cfg.region ? g_cfg.region : "(null)",
            g_cfg.boot_level);
    xdklog::write(msg);

    /* Mapped from decomp (R&C1 PAL):
     * - start_level(): bmain.c uses disc_table_g.alt[level] in PAL, stops audio, play_mpeg_movie, resets display.
     * - transition/intro: game_mode 0 shows intro overlay; pad press -> enter_main_menu().
     * - enter_main_menu(): game_mode=3, menu_system.state=0x2D.
     * - update_menu_system(): state 0/0x2D initializes preview scene.
     */
    if (has_movies(g_cfg)) {
        set_state(BOOT_MOVIES);
        xdklog::write("xdkgame: boot movies detected");
    } else {
        set_state(BOOT_TITLE);
        xdklog::write("xdkgame: no boot movies, going to title");
    }

    probe_game_data(g_cfg);
    if (has_level_data(g_cfg, g_cfg.boot_level)) {
        char m[128]; sprintf(m, "xdkgame: level_%02d data present", g_cfg.boot_level);
        xdklog::write(m);
    } else {
        char m[128]; sprintf(m, "xdkgame: level_%02d data missing", g_cfg.boot_level);
        xdklog::write(m);
    }

    /* Runtime not yet executing original game logic; this host tracks boot flow and data readiness. */
    g_status.game_logic_running = false;
    g_status.title_ready = has_level_data(g_cfg, g_cfg.boot_level);
    /* Prepare guest memory/runtime container (no game execution yet). */
    boot_runtime();
    decomp_options_load();
    decomp_detect_save();
    {
        char tp[256]; sprintf(tp, "%s\\global\\all_text\\000.bin", g_cfg.game_root ? g_cfg.game_root : "game:\\rac1\\pal");
        xdktextdb::init(tp);
    }
    return true;
}

void shutdown() {
    if (g_guest_ram) { xdk_guest_unmap_all(); xdk_guest_free_ram(g_guest_ram); g_guest_ram = NULL; }
    g_inited = false;
    g_status.game_logic_running = false;
}

static unsigned int g_guest_ticks = 0;

static void step_guest_stub() {
    /* J6h: real MIPS/EE execution not wired yet.
     * When wired, this will dispatch guest PC (recomp/interpreter/hybrid). */
    g_guest_ticks++;
}

/* Native mirror of mapped decomp flow (hybrid path):
 * game_mode 0 intro/title overlay -> enter_main_menu() => game_mode 3 state 0x2D.
 */
static void step_native_boot() {
    if (g_status.boot_state == BOOT_INIT) {
        g_status.boot_state = has_movies(g_cfg) ? BOOT_MOVIES : BOOT_TITLE;
        if (g_status.boot_state == BOOT_MOVIES) g_game_mode = 0; /* intro/title overlay */
    }
    if (g_status.boot_state == BOOT_MOVIES) {
        /* Decomp path: intro overlay (game_mode 0) waits for pad -> enter_main_menu(). */
        if (g_game_mode == 0 && hw_stub_pad_pressed_start_or_a()) {
            decomp_boot_tick_intro(1);
        }
    }
    if (g_status.boot_state == BOOT_TITLE) {
        if (g_game_mode == 0) decomp_boot_tick_intro(hw_stub_pad_pressed_start_or_a());
        if (g_game_mode == 3) decomp_update_menu_system(0);
    }
}

void tick(float /*dt_sec*/) {
    if (!g_inited) return;
    if (g_status.game_logic_running && g_status.guest_pc != 0) {
        step_guest_stub();
    } else {
        step_native_boot();
    }
}

bool draw(int /*fb_w*/, int /*fb_h*/) {
    if (!g_inited) return false;
    /* J6 TODO: render game-produced draw commands via d3d9 bridge */
    return false;
}

const Status& status() { return g_status; }

void notify_movies_done() { if (g_inited) set_state(BOOT_TITLE); }
void notify_level_loaded(int level) { if (!g_inited) return; g_status.current_level = level; set_state(BOOT_INGAME); }
void notify_title() { if (g_inited) set_state(BOOT_TITLE); }

void native_enter_main_menu() {
    if (!g_inited) return;
    /* Calls adapted decomp enter_main_menu() (mirrors PAL decomp). */
    decomp_enter_main_menu();
    g_status.boot_state = BOOT_TITLE;
    g_status.title_ready = (g_game_mode == 3);
    xdklog::write("xdkgame: native_enter_main_menu synced to decomp state");
}

void native_new_game(int level) {
    if (!g_inited) return;
    decomp_start_level(level);
    g_status.current_level = level;
    g_status.boot_state = BOOT_INGAME;
    char msg[128]; sprintf(msg, "xdkgame: native_new_game level=%d", level);
    xdklog::write(msg);
}

static uint16_t rd16le(const unsigned char* p){ return (uint16_t)p[0] | ((uint16_t)p[1]<<8); }
static uint32_t rd32le(const unsigned char* p){ return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }

static bool load_elf32_to_guest(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f,0,SEEK_END); long sz = ftell(f); fseek(f,0,SEEK_SET);
    if (sz < 52) { fclose(f); return false; }
    unsigned char* buf = (unsigned char*)malloc((size_t)sz);
    if (!buf) { fclose(f); return false; }
    if (fread(buf,1,(size_t)sz,f)!=(size_t)sz){ free(buf); fclose(f); return false; }
    fclose(f);
    if (!(buf[0]==0x7F && buf[1]=='E' && buf[2]=='L' && buf[3]=='F')) { free(buf); return false; }
    /* ELF32 LE (PS2 MIPS) */
    uint16_t ehsize = rd16le(buf+0x28);
    uint16_t phentsize = rd16le(buf+0x2A);
    uint16_t phnum = rd16le(buf+0x2C);
    uint32_t entry = rd32le(buf+0x18);
    char msg[256]; sprintf(msg, "xdkgame: ELF %s entry=0x%08X phnum=%u", path, entry, (unsigned)phnum);
    xdklog::write(msg);
    int loaded = 0;
    for (unsigned i=0;i<phnum;i++) {
        size_t off = (size_t)ehsize + (size_t)i*(size_t)phentsize;
        if (off + 32 > (size_t)sz) break;
        uint32_t type = rd32le(buf+off+0);
        uint32_t p_offset = rd32le(buf+off+4);
        uint32_t p_vaddr = rd32le(buf+off+8);
        uint32_t p_filesz = rd32le(buf+off+16);
        uint32_t p_memsz = rd32le(buf+off+20);
        if (type != 1 /*PT_LOAD*/) continue;
        if (p_offset + p_filesz > (uint32_t)sz) continue;
        for (uint32_t j=0;j<p_filesz;j++) {
            xdk_guest_store_u8((xdk_gaddr)(p_vaddr + j), buf[p_offset + j]);
        }
        for (uint32_t j=p_filesz;j<p_memsz && j < p_filesz + 0x200000u; j++) {
            xdk_guest_store_u8((xdk_gaddr)(p_vaddr + j), 0);
        }
        loaded++;
        sprintf(msg, "xdkgame: PT_LOAD vaddr=0x%08X filesz=0x%X memsz=0x%X", p_vaddr, p_filesz, p_memsz);
        xdklog::write(msg);
    }
    free(buf);
    sprintf(msg, "xdkgame: ELF loaded segments=%d", loaded);
    xdklog::write(msg);
    if (loaded > 0) {
        add_module(path, entry, (unsigned int)sz, true);
        g_status.guest_entry = entry;
        g_status.guest_pc = entry;
    }
    return loaded > 0;
}

bool load_blob_to_guest(const char* path, unsigned int guest_addr, unsigned int* out_size) {
    if (out_size) *out_size = 0;
    if (!path || !path[0]) return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return false; }
    unsigned char* buf = (unsigned char*)malloc((size_t)sz);
    if (!buf) { fclose(f); return false; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if ((long)rd != sz) { free(buf); return false; }
    /* copy into guest RAM window if mapped */
    for (long i = 0; i < sz; i++) {
        xdk_guest_store_u8((xdk_gaddr)(guest_addr + (unsigned int)i), buf[i]);
    }
    free(buf);
    if (out_size) *out_size = (unsigned int)sz;
    char msg[256]; sprintf(msg, "xdkgame: loaded blob %s -> 0x%08X (%ld bytes)", path, guest_addr, sz);
    xdklog::write(msg);
    add_module(path, guest_addr, (unsigned int)sz, true);
    return true;
}

bool boot_runtime() {
    if (!g_inited) return false;
    if (!g_guest_ram) {
        g_guest_ram = xdk_guest_alloc_ram(g_guest_ram_size);
        if (!g_guest_ram) {
            xdklog::write("xdkgame: guest RAM alloc failed");
            set_state(BOOT_ERROR);
            return false;
        }
        xdk_guest_map(0x00000000u, g_guest_ram_size, g_guest_ram);
        xdklog::write("xdkgame: guest RAM mapped (32MB)");
    }
    /* J6h: try loading PAL boot/module blobs if present in package. */
    unsigned int sz = 0;
    char p[256];
    const char* root = g_cfg.game_root ? g_cfg.game_root : "game:\\rac1\\pal";
    const char* elf_paths[] = {
        "game:\\rac1\\pal\\boot\\SCES_509.16",
        "game:\\rac1\\pal\\SCES_509.16",
        "game:\\iso_data\\rac1\\SCES_509.16",
        "game:\\SCES_509.16",
        NULL
    };
    bool elf_loaded = false;
    for (int i=0; elf_paths[i] && !elf_loaded; i++) {
        if (file_exists(elf_paths[i])) {
            elf_loaded = load_elf32_to_guest(elf_paths[i]);
            if (!elf_loaded) elf_loaded = load_blob_to_guest(elf_paths[i], 0x00100000u, &sz);
        }
    }
    sprintf(p, "%s\\boot.bin", root);
    if (!elf_loaded && file_exists(p)) load_blob_to_guest(p, 0x00100000u, &sz);
    (void)elf_loaded;

    g_status.game_logic_running = false; /* real execution not wired yet */
    if (g_status.boot_state == BOOT_INIT) set_state(BOOT_MOVIES);
    xdklog::write("xdkgame: boot_runtime prepared (execution pending)");
    return true;
}

} // namespace xdkgame
