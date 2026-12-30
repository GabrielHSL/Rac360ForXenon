#include "xdk_game_host.h"
#include "xdk_log.h"
#include "xdk_guest_mem.h"
#include "xdk_disc_io.h"
#include "xdk_draw_bridge.h"
#include "xdk_fs.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

namespace xdkgame {

static Config g_cfg;
static Status g_status;
static bool g_inited = false;
static void* g_guest_ram = NULL;
static uint32_t g_guest_ram_size = 32 * 1024 * 1024;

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
    return true;
}

void shutdown() {
    if (g_guest_ram) { xdk_guest_unmap_all(); xdk_guest_free_ram(g_guest_ram); g_guest_ram = NULL; }
    g_inited = false;
    g_status.game_logic_running = false;
}

void tick(float /*dt_sec*/) {
    if (!g_inited) return;
    /* J6 TODO: step original game loop tick.
     * For now, boot state is advanced by xdk_app when movies/title/level transitions happen. */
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
    /* J6h: try loading PAL boot/module blobs if present in package.
     * These names are placeholders until full ISO/module extraction is wired. */
    unsigned int sz = 0;
    char p[256];
    const char* root = g_cfg.game_root ? g_cfg.game_root : "game:\\rac1\\pal";
    sprintf(p, "%s\\boot\\SCES_509.16", root);
    if (file_exists(p)) load_blob_to_guest(p, 0x00100000u, &sz);
    sprintf(p, "%s\\boot.bin", root);
    if (file_exists(p)) load_blob_to_guest(p, 0x00100000u, &sz);

    g_status.game_logic_running = false; /* real execution not wired yet */
    if (g_status.boot_state == BOOT_INIT) set_state(BOOT_MOVIES);
    xdklog::write("xdkgame: boot_runtime prepared (execution pending)");
    return true;
}

} // namespace xdkgame
