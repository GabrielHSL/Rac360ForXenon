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
