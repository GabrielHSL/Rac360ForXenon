#include "xdk_decomp_bridge.h"
#include "xdk_log.h"
#include <string.h>
#include <stdio.h>

/* Minimal global state (guest-mirrored subset). */
int32_t g_game_mode = 0;
struct MenuSystemMin menu_system_min;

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
    struct MenuSystemMin* p = &menu_system_min;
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

/* Adapted subset from transition.c:
 * if (g_game_mode == 0 && pad pressed A/START) enter_main_menu();
 */
void decomp_boot_tick_intro(int pad_pressed) {
    if (g_game_mode == 0 && pad_pressed) {
        decomp_enter_main_menu();
    }
}
