#include "xdk_menu_draw.h"
#include "xdk_decomp_bridge.h"
#include "xdk_font.h"
#include "renderer/gl/gl.h"
#include <stdio.h>
#include <math.h>

namespace xdkmenu {
using namespace openrac::gl;

void draw_from_decomp_state(int fb_w, int fb_h) {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    if (g_game_mode == 0) {
        /* Intro/title overlay state (decomp mode 0): prompt */
        xdkfont::draw_text(420, 620, 1.8f, 1.0f, 1.0f, 1.0f, 0.95f, "Press START / A", fb_w, fb_h);
    } else if (g_game_mode == 3) {
        /* Menu system (decomp mode 3, state 0x2D/init preview). */
        char line[96];
        sprintf(line, "MENU STATE %ld", (long)menu_system.state);
        xdkfont::draw_text(180, 300, 2.2f, 1.0f, 0.95f, 0.55f, 1.0f, "> New Game", fb_w, fb_h);
        xdkfont::draw_text(180, 345, 1.8f, 0.75f, 0.75f, 0.75f, 1.0f, "  Options", fb_w, fb_h);
        xdkfont::draw_text(180, 380, 1.8f, 0.75f, 0.75f, 0.75f, 1.0f, "  Load Game", fb_w, fb_h);
        xdkfont::draw_text(180, 560, 1.2f, 0.55f, 0.65f, 0.75f, 0.9f, line, fb_w, fb_h);
    }
    glDisable(GL_BLEND);
}
}
