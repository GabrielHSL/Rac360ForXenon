#include "xdk_menu_draw.h"
#include "xdk_decomp_bridge.h"
#include "xdk_font.h"
#include "xdk_texture.h"
#include "xdk_textdb.h"
#include "xdk_log.h"
#include "renderer/gl/gl.h"
#include <stdio.h>
#include <math.h>

namespace xdkmenu {
using namespace openrac::gl;

static GLuint g_planet_tex = 0;
static bool g_planet_tried = false;
static GLuint g_panel_tex = 0;
static bool g_panel_tried = false;
static GLuint g_options_tex = 0;
static bool g_options_tried = false;

static void draw_tex_quad(GLuint tex, float x0,float y0,float x1,float y1, float a, int fb_w,int fb_h) {
    if (!tex) return;
    /* normalized to clip space */
    float nx0 = (x0/(float)fb_w)*2.0f - 1.0f;
    float nx1 = (x1/(float)fb_w)*2.0f - 1.0f;
    float ny0 = 1.0f - (y0/(float)fb_h)*2.0f;
    float ny1 = 1.0f - (y1/(float)fb_h)*2.0f;
    float v[] = {
        nx0,ny0,0, 0,0,0, 1,1,1,a,
        nx1,ny0,0, 1,0,0, 1,1,1,a,
        nx1,ny1,0, 1,1,0, 1,1,1,a,
        nx0,ny1,0, 0,1,0, 1,1,1,a,
    };
    unsigned short idx[] = {0,1,2,0,2,3};
    GLuint vb=0,eb=0; glGenBuffers(1,&vb); glGenBuffers(1,&eb);
    glBindBuffer(GL_ARRAY_BUFFER,vb); glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)sizeof(v),v,GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,eb); glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)sizeof(idx),idx,GL_DYNAMIC_DRAW);
    const GLsizei stride = 10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1f(glGetUniformLocation(0,"textured"),1.0f);
    glUniform1f(glGetUniformLocation(0,"tcc"),1.0f);
    glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vb); glDeleteBuffers(1,&eb);
}

void draw_from_decomp_state(int fb_w, int fb_h) {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    if (!g_planet_tried) {
        g_planet_tried = true;
        g_planet_tex = xdktex::load_png_rgba("game:\\rac1\\pal\\ui\\planet_00.png", 0, 0);
    }
    if (!g_panel_tried) {
        g_panel_tried = true;
        g_panel_tex = xdktex::load_png_rgba("game:\\rac1\\pal\\ui\\mission_00.png", 0, 0);
    }
    if (!g_options_tried) {
        g_options_tried = true;
        g_options_tex = xdktex::load_png_rgba("game:\\rac1\\pal\\ui\\options_00.png", 0, 0);
    }
    if (g_planet_tex) {
        draw_tex_quad(g_planet_tex, (float)fb_w - 360.0f, 120.0f, (float)fb_w - 60.0f, 420.0f, 0.85f, fb_w, fb_h);
    }
    if (g_panel_tex && g_menu_page == MENU_PAGE_MAIN) {
        draw_tex_quad(g_panel_tex, 760.0f, 450.0f, 1180.0f, 660.0f, 0.75f, fb_w, fb_h);
    }
    if (g_options_tex && g_menu_page == MENU_PAGE_OPTIONS) {
        draw_tex_quad(g_options_tex, 760.0f, 240.0f, 1180.0f, 560.0f, 0.80f, fb_w, fb_h);
    }

    if (g_game_mode == 0) {
        /* Intro/title overlay state (decomp mode 0): prompt */
        xdkfont::draw_text(420, 620, 1.8f, 1.0f, 1.0f, 1.0f, 0.95f, "Press START / A", fb_w, fb_h);
    } else if (g_game_mode == 3) {
        /* Adapted draw role of render_localized_ui_entry_list (func_0021C1B0):
         * renders focused list entries with selection highlight. */
        float pulse = 0.85f + 0.15f * (float)sinf((float)menu_system.update_count * 0.05f);
        if (g_menu_page == MENU_PAGE_MAIN) {
            for (int i=0;i<g_main_menu_item_count;i++) {
                float y = 300.0f + i*45.0f;
                char line[96];
                const bool sel = (i == g_main_menu_selected);
                const char* label = xdktextdb::lookup(g_main_menu_items[i].text_id, g_main_menu_items[i].label);
                sprintf(line, "%s %s", sel ? ">" : " ", label);
                if (sel) xdkfont::draw_text(180, y, 2.4f, 1.0f, 0.95f, 0.55f, pulse, line, fb_w, fb_h);
                else     xdkfont::draw_text(180, y, 2.0f, 0.75f, 0.75f, 0.75f, 1.0f, line, fb_w, fb_h);
            }
        } else if (g_menu_page == MENU_PAGE_LOAD) {
            xdkfont::draw_text(180, 260, 2.2f, 1.0f, 0.95f, 0.55f, 1.0f, "Load Game", fb_w, fb_h);
            for (int i=0;i<3;i++) {
                char line[96];
                if (g_save_detected && i==0) sprintf(line, "Save Slot %d: R&C1 Save (detected)", i+1);
                else sprintf(line, "Save Slot %d: Empty", i+1);
                float y = 330.0f + i*40.0f;
                xdkfont::draw_text(200, y, 1.7f, 0.80f, 0.80f, 0.80f, 1.0f, line, fb_w, fb_h);
            }
            xdkfont::draw_text(180, 500, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, "B / START - Back", fb_w, fb_h);
        } else if (g_menu_page == MENU_PAGE_OPTIONS) {
            xdkfont::draw_text(180, 260, 2.2f, 1.0f, 0.95f, 0.55f, 1.0f, "Options", fb_w, fb_h);
            const char* items[3] = {"Sound", "Screen (TBD)", "Back"};
            for (int i=0;i<3;i++) {
                float y = 330.0f + i*40.0f;
                char line[96]; const bool sel = (g_main_menu_selected==i);
                sprintf(line, "%s %s", sel?">":" ", items[i]);
                if (sel) xdkfont::draw_text(180, y, 2.0f, 1.0f, 0.95f, 0.55f, pulse, line, fb_w, fb_h);
                else xdkfont::draw_text(180, y, 1.8f, 0.75f,0.75f,0.75f,1.0f, line, fb_w, fb_h);
            }
            xdkfont::draw_text(180, 500, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, "A - Select   B - Back", fb_w, fb_h);
        } else if (g_menu_page == MENU_PAGE_SOUND) {
            xdkfont::draw_text(180, 260, 2.2f, 1.0f, 0.95f, 0.55f, 1.0f, "Sound Options", fb_w, fb_h);
            char l1[64], l2[64];
            sprintf(l1, "%s Music: %s", g_main_menu_selected==0?">":" ", g_opt_music ? "On" : "Off");
            sprintf(l2, "%s SFX: %s",   g_main_menu_selected==1?">":" ", g_opt_sfx ? "On" : "Off");
            if (g_main_menu_selected==0) xdkfont::draw_text(180,340,1.9f,1.0f,0.95f,0.55f,pulse,l1,fb_w,fb_h);
            else xdkfont::draw_text(180,340,1.7f,0.85f,0.85f,0.85f,1.0f,l1,fb_w,fb_h);
            if (g_main_menu_selected==1) xdkfont::draw_text(180,380,1.9f,1.0f,0.95f,0.55f,pulse,l2,fb_w,fb_h);
            else xdkfont::draw_text(180,380,1.7f,0.85f,0.85f,0.85f,1.0f,l2,fb_w,fb_h);
            xdkfont::draw_text(180, 500, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, "A/LEFT/RIGHT - Toggle   B - Back", fb_w, fb_h);
        } else if (g_menu_page == MENU_PAGE_NEWGAME) {
            xdkfont::draw_text(180, 280, 2.2f, 1.0f, 0.95f, 0.55f, 1.0f, "New Game", fb_w, fb_h);
            xdkfont::draw_text(180, 340, 1.8f, 0.85f, 0.85f, 0.85f, 1.0f, "Start a new adventure?", fb_w, fb_h);
            xdkfont::draw_text(180, 390, 1.6f, 0.75f, 0.95f, 0.75f, 1.0f, "A / START - Confirm", fb_w, fb_h);
            xdkfont::draw_text(180, 425, 1.5f, 0.65f, 0.65f, 0.65f, 1.0f, "B - Back", fb_w, fb_h);
        }
        char line[96];
        sprintf(line, "menu state=%ld  (decomp mode 3)", (long)menu_system.state);
        xdkfont::draw_text(180, 560, 1.1f, 0.55f, 0.65f, 0.75f, 0.8f, line, fb_w, fb_h);
    }
    glDisable(GL_BLEND);
}
}
