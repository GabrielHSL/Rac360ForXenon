#include "xdk_decomp_bridge.h"
#include "xdk_decomp_hw.h"
#include "xdk_log.h"
#include "xdk_fs.h"
#include <string.h>
#include <stdio.h>

/* Minimal global state (guest-mirrored subset). */
int32_t g_game_mode = 0;
struct MenuSystemState menu_system;
/* pause_menu_start_page (D_001D4948) screens (from build-sn/data_inc):
 * [0]=D_001D4A18 update=func_0021BB90(update_menu_entry_actions) draw=func_0021C1B0(render_localized_ui_entry_list)
 * [1]=D_001CE678 static
 * [2]=D_001CE678 static
 * [3]=D_001D4A18 same handlers
 * [4]=D_001D4A68 update=func_0021BB90 draw=func_0021C1B0
 * [5]=D_001D4AB8 update=func_0021BB90 draw=func_0021C1B0
 * Real handlers exist in decomp (pause.c / pause_fixed.s); adapted stubs here keep flow on XDK. */
static int decomp_update_menu_entry_actions_stub(void*) { return 0; }
static int decomp_render_localized_ui_entry_list_stub(void*) { return 0; }
static void decomp_menu_screen_nop(void*, int) {}

static MenuScreenMin g_start_screens[6] = {
    { decomp_update_menu_entry_actions_stub, decomp_render_localized_ui_entry_list_stub, decomp_menu_screen_nop, decomp_menu_screen_nop, "D_001D4A18/update_menu_entry_actions" },
    { 0, 0, 0, 0, "D_001CE678/static" },
    { 0, 0, 0, 0, "D_001CE678/static" },
    { decomp_update_menu_entry_actions_stub, decomp_render_localized_ui_entry_list_stub, decomp_menu_screen_nop, decomp_menu_screen_nop, "D_001D4A18/update_menu_entry_actions" },
    { decomp_update_menu_entry_actions_stub, decomp_render_localized_ui_entry_list_stub, decomp_menu_screen_nop, decomp_menu_screen_nop, "D_001D4A68/update_menu_entry_actions" },
    { decomp_update_menu_entry_actions_stub, decomp_render_localized_ui_entry_list_stub, decomp_menu_screen_nop, decomp_menu_screen_nop, "D_001D4AB8/update_menu_entry_actions" },
};

struct MenuPageMin g_pause_menu_start_page = { 2 };
/* Start list items decoded from build-sn/data_inc:
 * D_001D4A18 -> D_001D49D0: MenuTextItem{text=0x4F2A, action=4, param=D_001D5008} (New Game flow)
 * D_001D4A68 -> D_001D49E8: MenuTextItem{text=0x4F28, action=5, param=D_001D4F80} (Load/slot flow)
 * D_001D4AB8 -> D_001D4A00: MenuTextItem{text=0x4EE7, action=3, param=D_001D4B08} (Options page)
 * Each screen is a 1-item list; up/down links cycle A18<->A68<->AB8.
 */
enum { ACT_NONE=0, ACT_NEW_GAME=1, ACT_OPEN_LOAD=2, ACT_OPEN_OPTIONS=3 };
struct MenuItemAction { const char* label; int action; unsigned short text_id; unsigned short decomp_action; };
static const MenuItemAction g_start_items[] = {
    {"New Game",  ACT_NEW_GAME,    0x4F2A, 4}, /* decomp action 4: mode_freeze_init_r2 */
    {"Load Game", ACT_OPEN_LOAD,   0x4F28, 5}, /* decomp action 5: mode_freeze_init_r2 */
    {"Options",   ACT_OPEN_OPTIONS,0x4EE7, 3}, /* decomp action 3: menu_system.next = page */
};
const MenuItemMin g_main_menu_items[] = {
    {"New Game", 0, 0x4F2A},
    {"Load Game", 1, 0x4F28},
    {"Options", 2, 0x4EE7},
};
int g_main_menu_item_count = 3;
int g_main_menu_selected = 0;
int g_menu_page = MENU_PAGE_MAIN;
int g_opt_music = 1;
int g_opt_sfx = 1;
int g_save_detected = 0;
int g_menu_action_new_game = 0;
int g_freeze_timer = 0;
int g_freeze_kind = 0;
static int g_freeze_action = 0; /* ACT_NEW_GAME / ACT_OPEN_LOAD */

/* Adapted from R&C1 PAL decomp: game/ui/pause.c enter_main_menu()
 * Original:
 *   MenuSystem *p = (MenuSystem *)menu_system;
 *   g_game_mode = 3;
 *   p->state = 0x2D;
 *   p->close_request = 0;
 *   p->unk10 = 0;
 *   p->update_count = 0;
 */
void decomp_enter_main_menu(void) {
    struct MenuSystemState* p = &menu_system;
    g_game_mode = 3;
    p->state = 0x2D;
    p->close_request = 0;
    p->unk10 = 0;
    p->update_count = 0;
    xdklog::write("decomp: enter_main_menu() => game_mode=3 state=0x2D");
}

/* Adapted subset from bmain.c start_level() (PAL path).
 * Original selects disc_table.alt[level] when pal_mode!=0, stops audio,
 * fades, plays movie, resets display, sets g_game_mode 1->0.
 * Hardware/movie side is handled by XDK modules; here we mirror state. */
void decomp_start_level(int level) {
    char msg[128];
    if (level < 0) return;
    sprintf(msg, "decomp: start_level(%d) [PAL alt path/state subset]", level);
    xdklog::write(msg);
    g_game_mode = 1; /* loading */
    /* TODO: disc_table.alt[level] lookup + movie/audio/display via adapters */
    g_game_mode = 0; /* back to gameplay/intro state after load */
}

void decomp_options_load(void) {
    std::vector<unsigned char> b;
    if (!xdkfs::read_all("game:\\rac1\\pal\\ui\\options.cfg", b)) return;
    for (size_t i = 0; i + 1 < b.size(); ++i) {
        if (b[i] == 'M' && b[i+1] == '=') g_opt_music = (i+2 < b.size() && b[i+2]=='0') ? 0 : 1;
        if (b[i] == 'S' && b[i+1] == '=') g_opt_sfx = (i+2 < b.size() && b[i+2]=='0') ? 0 : 1;
    }
    xdklog::write("decomp: options loaded");
}

void decomp_options_save(void) {
    char buf[64];
    sprintf(buf, "M=%d\nS=%d\n", g_opt_music ? 1 : 0, g_opt_sfx ? 1 : 0);
    xdkfs::write_all("game:\\rac1\\pal\\ui\\options.cfg", buf, strlen(buf));
}

void decomp_detect_save(void) {
    g_save_detected = 0;
    if (xdkfs::exists("game:\\rac1\\pal\\save\\save.bin")) { g_save_detected = 1; return; }
    std::vector<std::string> files = xdkfs::list_files("game:\\rac1\\pal\\save", ".sav");
    if (!files.empty()) g_save_detected = 1;
}

/* Adapted from decomp pause.c: update_menu_entry_actions (func_0021BB90).
 * Real version operates on MenuScreen/MenuSystem/PadState globals and action tables.
 * This XDK adaptation preserves the core behavior for the start-page list:
 * - up/down selection with wrap
 * - confirm executes action (New Game / Load / Options)
 * - back closes subpage
 */
static int decomp_update_menu_entry_actions_adapted(const MenuInput& in) {
    if (g_menu_page == MENU_PAGE_MAIN) {
        if (in.up) {
            g_main_menu_selected--;
            if (g_main_menu_selected < 0) g_main_menu_selected = g_main_menu_item_count - 1;
        }
        if (in.down) {
            g_main_menu_selected++;
            if (g_main_menu_selected >= g_main_menu_item_count) g_main_menu_selected = 0;
        }
        if (in.a || in.start) {
            /* Mirrors action dispatch by selected entry (MenuTextItem.action). */
            int act = ACT_NONE;
            if (g_main_menu_selected >= 0 && g_main_menu_selected < 3) act = g_start_items[g_main_menu_selected].action;
            if (act == ACT_NEW_GAME) {
                /* decomp action 4: mode_freeze_init_r2(3, D_001D5008, 0) */
                g_freeze_kind = 3;
                g_freeze_action = ACT_NEW_GAME;
                g_freeze_timer = 30;
                g_game_mode = 4; /* freeze */
                g_menu_page = MENU_PAGE_NEWGAME;
                return 0;
            } else if (act == ACT_OPEN_LOAD) {
                /* decomp action 5: mode_freeze_init_r2(3, D_001D4F80, 0) */
                g_freeze_kind = 3;
                g_freeze_action = ACT_OPEN_LOAD;
                g_freeze_timer = 30;
                g_game_mode = 4; /* freeze */
                g_menu_page = MENU_PAGE_LOAD;
                decomp_detect_save();
                return 0;
            } else if (act == ACT_OPEN_OPTIONS) {
                /* decomp action 3: menu_system.next = D_001D4B08 */
                g_menu_page = MENU_PAGE_OPTIONS;
                g_main_menu_selected = 0;
                return 0;
            }
        }
        return 0;
    }

    if (g_menu_page == MENU_PAGE_OPTIONS) {
        /* options list: 0 Sound, 1 Screen, 2 Back (adapted) */
        if (in.up) { g_main_menu_selected--; if (g_main_menu_selected < 0) g_main_menu_selected = 2; }
        if (in.down) { g_main_menu_selected++; if (g_main_menu_selected > 2) g_main_menu_selected = 0; }
        if (in.a || in.start) {
            if (g_main_menu_selected == 0) { g_menu_page = MENU_PAGE_SOUND; g_main_menu_selected = 0; return 0; }
            if (g_main_menu_selected == 2) { g_menu_page = MENU_PAGE_MAIN; g_main_menu_selected = 2; return -1; }
        }
        if (in.b) { g_menu_page = MENU_PAGE_MAIN; g_main_menu_selected = 2; return -1; }
        return 0;
    }

    if (g_menu_page == MENU_PAGE_SOUND) {
        if (in.up || in.down) { g_main_menu_selected = (g_main_menu_selected == 0) ? 1 : 0; }
        if (in.left || in.right || in.a) {
            if (g_main_menu_selected == 0) { g_opt_music = g_opt_music ? 0 : 1; decomp_options_save(); }
            else { g_opt_sfx = g_opt_sfx ? 0 : 1; decomp_options_save(); }
        }
        if (in.b || in.start) { g_menu_page = MENU_PAGE_OPTIONS; g_main_menu_selected = 0; return -1; }
        return 0;
    }

    if (g_menu_page == MENU_PAGE_LOAD) {
        if (g_freeze_timer > 0) g_freeze_timer--;
        if (in.b || in.start) {
            g_menu_page = MENU_PAGE_MAIN;
            g_game_mode = 3;
            g_freeze_kind = 0;
            g_freeze_timer = 0;
            return -1;
        }
        return 0;
    }

    if (g_menu_page == MENU_PAGE_NEWGAME) {
        if (g_freeze_timer > 0) g_freeze_timer--;
        if ((in.a || in.start) && g_freeze_timer == 0) {
            g_menu_action_new_game = 1; /* confirm -> start */
            g_game_mode = 3;
            g_freeze_kind = 0;
            return 0;
        }
        if (in.b) {
            g_menu_page = MENU_PAGE_MAIN;
            g_game_mode = 3;
            g_freeze_kind = 0;
            g_freeze_timer = 0;
            return -1;
        }
        return 0;
    }
    return 0;
}

void decomp_menu_handle_input(const MenuInput& in) {
    if (g_game_mode != 3 && g_game_mode != 4) return;
    decomp_update_menu_entry_actions_adapted(in);
}

/* Adapted subset from transition.c:
 * if (g_game_mode == 0 && pad pressed A/START) enter_main_menu();
 */
void decomp_boot_tick_intro(int pad_pressed) {
    if (g_game_mode == 0 && pad_pressed) {
        decomp_enter_main_menu();
    }
}

/* Adapted subset from pause.c initialize_menu_preview_scene() (PAL).
 * Original sets state=2, current/next page, allocates buffers, creates preview mobys.
 * We mirror the state transition; rendering/assets are handled by XDK adapters. */
void decomp_initialize_menu_preview_scene(void) {
    menu_system.state = 2;
    menu_system.current = &g_pause_menu_start_page;
    menu_system.next = &g_pause_menu_start_page;
    menu_system.close_request = 0;
    menu_system.unk10 = 0;
    menu_system.timer = 0;
    hw_stub_vsync();
    xdklog::write("decomp: initialize_menu_preview_scene() => state=2 (stubbed assets)");
}

/* Adapted subset from pause.c update_menu_system().
 * Handles title-entry and basic page-switch states (stubbed assets/handlers). */
void decomp_update_menu_system(int /*pad_pressed*/) {
    menu_system.update_count++;
    if (menu_system.update_count > 0x7D00) menu_system.update_count = 0x7D00;

    if (menu_system.state == 0 || menu_system.state == 0x2D) {
        decomp_initialize_menu_preview_scene();
        return;
    }

    if (menu_system.state == 1) {
        /* page switch timer */
        if (menu_system.timer > 0) menu_system.timer--;
        if (menu_system.timer == 0 && menu_system.next) {
            menu_system.current = menu_system.next;
            menu_system.next = 0;
            menu_system.state = menu_system.current->state;
            /* real decomp would call enter handlers for screens */
        }
        return;
    }

    if (menu_system.next != 0 && menu_system.current != 0) {
        /* real decomp would play sound + call leave handlers + animate */
        if (menu_system.current == menu_system.next) {
            menu_system.next = 0;
        } else {
            /* begin page leave; simplified: switch immediately */
            menu_system.current = menu_system.next;
            menu_system.next = 0;
            menu_system.state = menu_system.current->state;
        }
    }
}
