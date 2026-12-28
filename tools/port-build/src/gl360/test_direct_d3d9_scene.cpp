// SPDX-License-Identifier: GPL-3.0-or-later
// XDK smoke: small "scene" (several colored/textured meshes) rendered via d3d9_gl
// using the direct-renderer GL contract. C++03-safe for XDK cl.exe.
#include "renderer/gl/gl.h"
#include "d3d9_gl.h"

#ifdef _XBOX
#include <xtl.h>
#else
#include <cstdio>
#endif
#include <stdint.h>
#include <string.h>
#include <math.h>

static void append_log(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_scene.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD w = 0; WriteFile(f, msg, (DWORD)strlen(msg), &w, NULL);
        WriteFile(f, "\r\n", 2, &w, NULL); CloseHandle(f);
    }
#else
    std::printf("%s\n", msg);
#endif
}

static void set_common_state() {
    using namespace openrac::gl;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUniform2f(glGetUniformLocation(0, "pixel_offset"), 0.0f, 0.0f);
    glUniform1f(glGetUniformLocation(0, "fog_enable"), 0.0f);
    glUniform3f(glGetUniformLocation(0, "fog_colour"), 0.0f, 0.0f, 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_test"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_ref"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_keep_failing"), 0.0f);
    glUniform1i(glGetUniformLocation(0, "tex_T0"), 0);
}

static void draw_mesh(const float* verts, int vcount, const unsigned short* idx, int icount,
                      float ox, float oy, float oz, float scale, bool textured) {
    using namespace openrac::gl;
    /* CPU transform into clip-ish space (simple ortho-like placement). */
    /* vertex layout: x,y,z, s,t,q, r,g,b,a (10 floats) */
    float tmp[10 * 64];
    if (vcount > 64) vcount = 64;
    for (int i = 0; i < vcount; ++i) {
        const float* s = verts + i * 10;
        float* d = tmp + i * 10;
        d[0] = (s[0] * scale) + ox;
        d[1] = (s[1] * scale) + oy;
        d[2] = (s[2] * scale) + oz;
        d[3]=s[3]; d[4]=s[4]; d[5]=s[5]; d[6]=s[6]; d[7]=s[7]; d[8]=s[8]; d[9]=s[9];
    }
    GLuint vbo=0, ebo=0;
    glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vcount*10*sizeof(float)), tmp, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(icount*sizeof(unsigned short)), idx, GL_STATIC_DRAW);
    const GLsizei stride = 10 * sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glUniform1f(glGetUniformLocation(0, "textured"), textured ? 1.0f : 0.0f);
    glUniform1f(glGetUniformLocation(0, "tcc"), textured ? 1.0f : 0.0f);
    glUniform1f(glGetUniformLocation(0, "tfx"), textured ? 1.0f : 0.0f);
    glUniform1f(glGetUniformLocation(0, "tex_alpha_scale"), 1.0f);
    glDrawElements(GL_TRIANGLES, icount, GL_UNSIGNED_SHORT, (const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
}

int main() {
    const int W=1280,H=720;
    openrac::d3d9_gl::set_screen(W,H);
    using namespace openrac::gl;

    /* Texture: 2x2 red/green/blue/white */
    GLuint tex=0; glGenTextures(1,&tex); glBindTexture(GL_TEXTURE_2D, tex);
    uint8_t pixels[16] = {255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,255,255};
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,2,2,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glViewport(0,0,W,H);
    set_common_state();
    glClearColor(0.15f, 0.2f, 0.35f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);

    /* Cube-like quad mesh (front face + top face) as simple scene geometry. */
    float cube[] = {
        /* front */
        -1.f,-1.f, 0.f, 0.f,0.f,1.f, 1.f,1.f,1.f,1.f,
         1.f,-1.f, 0.f, 1.f,0.f,1.f, 1.f,1.f,1.f,1.f,
         1.f, 1.f, 0.f, 1.f,1.f,1.f, 1.f,1.f,1.f,1.f,
        -1.f, 1.f, 0.f, 0.f,1.f,1.f, 1.f,1.f,1.f,1.f,
        /* top */
        -1.f, 1.f, 0.f, 0.f,0.f,1.f, 0.7f,0.7f,0.7f,1.f,
         1.f, 1.f, 0.f, 1.f,0.f,1.f, 0.7f,0.7f,0.7f,1.f,
         1.f, 1.f,-1.f, 1.f,1.f,1.f, 0.5f,0.5f,0.5f,1.f,
        -1.f, 1.f,-1.f, 0.f,1.f,1.f, 0.5f,0.5f,0.5f,1.f,
    };
    unsigned short cubeIdx[] = {0,1,2, 0,2,3, 4,5,6, 4,6,7};

    /* "Ground" quad */
    float ground[] = {
        -1.f,0.f,-1.f, 0.f,0.f,1.f, 0.2f,0.6f,0.2f,1.f,
         1.f,0.f,-1.f, 1.f,0.f,1.f, 0.2f,0.6f,0.2f,1.f,
         1.f,0.f, 1.f, 1.f,1.f,1.f, 0.2f,0.6f,0.2f,1.f,
        -1.f,0.f, 1.f, 0.f,1.f,1.f, 0.2f,0.6f,0.2f,1.f,
    };
    unsigned short groundIdx[] = {0,1,2, 0,2,3};

    /* Draw ground (untextured) */
    draw_mesh(ground,4,groundIdx,6, 0.0f,-0.4f,0.5f, 0.8f, false);
    /* Draw textured cubes */
    draw_mesh(cube,8,cubeIdx,12, -0.35f,-0.2f,0.3f, 0.25f, true);
    draw_mesh(cube,8,cubeIdx,12,  0.30f,-0.25f,0.4f, 0.20f, true);
    /* Draw one untextured cube */
    draw_mesh(cube,8,cubeIdx,12,  0.0f,-0.1f,0.6f, 0.15f, false);

    glFinish();
    uint8_t center[4]={0,0,0,0};
    glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,center);
    char msg[128];
    sprintf(msg, "d3d9_gl_scene: center rgba=(%u,%u,%u,%u)", (unsigned)center[0],(unsigned)center[1],(unsigned)center[2],(unsigned)center[3]);
    append_log(msg);
    /* should not be clear color; should be some drawn geometry */
    bool ok = !(center[0]==38 && center[1]==51 && center[2]==89); /* not exact clear color 0.15,0.2,0.35 */
    ok = ok && (center[3] == 255);
    append_log(ok ? "d3d9_gl_scene: PASS" : "d3d9_gl_scene: FAIL");
    append_log("d3d9_gl_scene: done");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    for (int i=0;i<300;++i) { Sleep(16); }
#endif
    return ok ? 0 : 1;
}
