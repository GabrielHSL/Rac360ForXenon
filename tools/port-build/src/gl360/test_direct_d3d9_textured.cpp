// SPDX-License-Identifier: GPL-3.0-or-later
#include "renderer/gl/gl.h"
#include "d3d9_gl.h"

#ifdef _XBOX
#include <xtl.h>
#else
#include <cstdio>
#endif

#include <stdint.h>
#include <string.h>

static void append_log(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_tex.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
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

int main() {
    const int W = 1280;
    const int H = 720;
    openrac::d3d9_gl::set_screen(W, H);
    using namespace openrac::gl;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    /* 2x2 RGBA: red, green, blue, white */
    uint8_t pixels[16] = {
        255,0,0,255,   0,255,0,255,
        0,0,255,255,   255,255,255,255,
    };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glViewport(0, 0, W, H);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    /* Clip-space fullscreen quad. attrib0=pos(xy), attrib1=stq, attrib2=rgba color */
    float verts[] = {
        /* x,   y,  s, t, q,   r,g,b,a */
        -1.f,-1.f, 0.f,0.f,1.f, 1.f,1.f,1.f,1.f,
         1.f,-1.f, 1.f,0.f,1.f, 1.f,1.f,1.f,1.f,
        -1.f, 1.f, 0.f,1.f,1.f, 1.f,1.f,1.f,1.f,
         1.f, 1.f, 1.f,1.f,1.f, 1.f,1.f,1.f,1.f,
    };
    const GLsizei stride = 9 * sizeof(float);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, verts + 0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, verts + 2);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, verts + 5);

    /* Direct-renderer uniform contract (see d3d9_gl.cpp). */
    glUniform2f(glGetUniformLocation(0, "pixel_offset"), 0.0f, 0.0f);
    glUniform1f(glGetUniformLocation(0, "textured"), 1.0f);
    glUniform1f(glGetUniformLocation(0, "tcc"), 1.0f);        /* DECAL-ish: use texture color */
    glUniform1f(glGetUniformLocation(0, "tfx"), 1.0f);
    glUniform1f(glGetUniformLocation(0, "tex_alpha_scale"), 1.0f);
    glUniform1f(glGetUniformLocation(0, "fog_enable"), 0.0f);
    glUniform3f(glGetUniformLocation(0, "fog_colour"), 0.0f, 0.0f, 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_test"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_ref"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_keep_failing"), 0.0f);
    glUniform1i(glGetUniformLocation(0, "tex_T0"), 0);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glFinish();

    uint8_t center[4] = {0,0,0,0};
    glReadPixels(W/2, H/2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center);
    char msg[128];
    /* 2x2 nearest at UV (0.5,0.5): samples texel boundary; accept any of the 4 texels. */
    sprintf(msg, "d3d9_gl_tex: center rgba=(%u,%u,%u,%u)", (unsigned)center[0], (unsigned)center[1], (unsigned)center[2], (unsigned)center[3]);
    append_log(msg);
    bool ok = (center[3] == 255) && ((center[0] == 255) || (center[1] == 255) || (center[2] == 255));
    append_log(ok ? "d3d9_gl_tex: PASS" : "d3d9_gl_tex: FAIL");
    append_log("d3d9_gl_tex: done");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    /* Keep frame visible briefly, then exit cleanly (no forced reboot). */
    for (int i = 0; i < 300; ++i) { Sleep(16); }
#endif
    return ok ? 0 : 1;
}
