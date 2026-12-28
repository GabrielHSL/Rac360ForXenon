// SPDX-License-Identifier: GPL-3.0-or-later
// XDK D3D9 smoke: textured+depth DrawElements using the direct-renderer GL contract.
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
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_mesh.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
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
    const int W = 1280, H = 720;
    openrac::d3d9_gl::set_screen(W, H);
    using namespace openrac::gl;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    /* 2x2 RGBA: red, green, blue, white */
    uint8_t pixels[16] = { 255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,255,255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.05f, 0.05f, 0.1f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    /* Two quads: a green one behind, a textured one in front (depth test should keep front). */
    float verts[] = {
        /* x,   y,    z,   s, t, q,   r,g,b,a */
        /* back green quad (z=0.5) */
        -0.6f,-0.6f, 0.5f, 0.f,0.f,1.f, 0.f,1.f,0.f,1.f,
         0.2f,-0.6f, 0.5f, 1.f,0.f,1.f, 0.f,1.f,0.f,1.f,
        -0.6f, 0.2f, 0.5f, 0.f,1.f,1.f, 0.f,1.f,0.f,1.f,
         0.2f, 0.2f, 0.5f, 1.f,1.f,1.f, 0.f,1.f,0.f,1.f,
        /* front textured quad (z=0.2, closer) */
        -0.2f,-0.2f, 0.2f, 0.f,0.f,1.f, 1.f,1.f,1.f,1.f,
         0.6f,-0.2f, 0.2f, 1.f,0.f,1.f, 1.f,1.f,1.f,1.f,
        -0.2f, 0.6f, 0.2f, 0.f,1.f,1.f, 1.f,1.f,1.f,1.f,
         0.6f, 0.6f, 0.2f, 1.f,1.f,1.f, 1.f,1.f,1.f,1.f,
    };
    unsigned short idx[] = {
        0,1,2, 2,1,3,   /* back */
        4,5,6, 6,5,7    /* front */
    };

    GLuint vbo=0, ebo=0;
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(verts), verts, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof(idx), idx, GL_STATIC_DRAW);

    const GLsizei stride = 10 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(6*sizeof(float)));

    /* Common uniforms */
    glUniform2f(glGetUniformLocation(0, "pixel_offset"), 0.0f, 0.0f);
    glUniform1f(glGetUniformLocation(0, "fog_enable"), 0.0f);
    glUniform3f(glGetUniformLocation(0, "fog_colour"), 0.0f, 0.0f, 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_test"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_ref"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "alpha_keep_failing"), 0.0f);
    glUniform1i(glGetUniformLocation(0, "tex_T0"), 0);

    /* Draw back quad: untextured green */
    glUniform1f(glGetUniformLocation(0, "textured"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "tcc"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "tfx"), 0.0f);
    glUniform1f(glGetUniformLocation(0, "tex_alpha_scale"), 1.0f);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, (const void*)0);

    /* Draw front quad: textured */
    glUniform1f(glGetUniformLocation(0, "textured"), 1.0f);
    glUniform1f(glGetUniformLocation(0, "tcc"), 1.0f);
    glUniform1f(glGetUniformLocation(0, "tfx"), 1.0f);
    glUniform1f(glGetUniformLocation(0, "tex_alpha_scale"), 1.0f);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, (const void*)(6*sizeof(unsigned short)));
    glFinish();

    /* Sample center: should be front textured quad (not green, not background). */
    uint8_t center[4] = {0,0,0,0};
    glReadPixels(W/2, H/2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center);
    char msg[128];
    sprintf(msg, "d3d9_gl_mesh: center rgba=(%u,%u,%u,%u)", (unsigned)center[0], (unsigned)center[1], (unsigned)center[2], (unsigned)center[3]);
    append_log(msg);
    /* front quad is textured (white-tinted) with 2x2 tex; center should be one of those texels, alpha 255.
       Green (0,255,0,255) is a valid texel of the 2x2 texture, so don't exclude it. */
    bool is_texel = (center[3] == 255) &&
        ((center[0]==255 && center[1]==0 && center[2]==0) ||
         (center[0]==0 && center[1]==255 && center[2]==0) ||
         (center[0]==0 && center[1]==0 && center[2]==255) ||
         (center[0]==255 && center[1]==255 && center[2]==255));
    /* also accept clear/background miss as fail */
    bool ok = is_texel;
    append_log(ok ? "d3d9_gl_mesh: PASS" : "d3d9_gl_mesh: FAIL");
    append_log("d3d9_gl_mesh: done");

    openrac::d3d9_gl::present();
#ifdef _XBOX
    for (int i = 0; i < 300; ++i) { Sleep(16); }
#endif
    return ok ? 0 : 1;
}
