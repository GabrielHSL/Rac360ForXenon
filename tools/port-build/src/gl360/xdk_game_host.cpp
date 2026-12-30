#include "xdk_game_host.h"
#include "xdk_log.h"
#include "xdk_guest_mem.h"
#include "xdk_disc_io.h"
#include "xdk_draw_bridge.h"
#include <string.h>
#include <stdio.h>

namespace xdkgame {

static Config g_cfg;
static Status g_status;
static bool g_inited = false;

bool init(const Config& cfg) {
    g_cfg = cfg;
    memset(&g_status, 0, sizeof(g_status));
    g_status.current_level = -1;
    g_inited = true;
    char msg[256];
    sprintf(msg, "xdkgame: init root=%s region=%s boot=%d (skeleton)",
            g_cfg.game_root ? g_cfg.game_root : "(null)",
            g_cfg.region ? g_cfg.region : "(null)",
            g_cfg.boot_level);
    xdklog::write(msg);
    /* J6 TODO (mapped from decomp):
     * - start_level(): out/work/rac1-decomp/src/game/system/bmain.c
     *   PAL uses disc_table_g.alt[level] (a,b), stops audio, play_mpeg_movie, resets display.
     * - transition/intro loop calls start_level(): out/work/rac1-decomp/src/game/ui/transition.c
     *   (cycles levels when game_mode==0 after timeout).
     * - game_mode (D_0015F6E8) observed states:
     *   0 = intro/title overlay (draws intro overlay, pad press -> enter_main_menu())
     *   3 = menu system (update_menu_system)
     *   4 = freeze (update_mode_freeze)
     * - enter_main_menu() (game/ui/pause.c): sets game_mode=3, menu_system.state=0x2D.
     * - Next: map menu state 0x2D handlers/assets/overlays and required init chain.
     * - load decomp/game modules for R&C1 PAL boot/title
     * - init guest memory windows and disc/data IO
     * - enter game boot state (start_level / title flow)
     */
    g_status.game_logic_running = false;
    g_status.title_ready = false;
    g_status.boot_state = BOOT_INIT;
    return true;
}

void shutdown() {
    g_inited = false;
    g_status.game_logic_running = false;
}

void tick(float /*dt_sec*/) {
    if (!g_inited) return;
    /* J6 TODO: step original game loop tick */
}

bool draw(int /*fb_w*/, int /*fb_h*/) {
    if (!g_inited) return false;
    /* J6 TODO: render game-produced draw commands via d3d9 bridge */
    return false;
}

const Status& status() { return g_status; }

} // namespace xdkgame
