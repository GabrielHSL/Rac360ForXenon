// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Smoke test for the D3D9 backend of openrac::gl (tools/port-build/src/gl360/d3d9_gl.cpp).
// Built with the official XDK (see tools/xdk-wine/). It proves the GL surface used by the
// renderer can be backed by real D3D9: clear -> readback -> (on console) present.

#ifdef _XBOX
#include <xtl.h>
#else
#error "test_direct_d3d9.cpp is built with the official Xbox 360 XDK (see tools/xdk-wine/)"
#endif

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "renderer/gl/gl.h"
#include "d3d9_gl.h"

static void log_line(const char* msg) {
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_gl_smoke.log", GENERIC_WRITE, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD written = 0;
        WriteFile(f, msg, (DWORD)strlen(msg), &written, NULL);
        WriteFile(f, "\r\n", 2, &written, NULL);
        CloseHandle(f);
    }
}

int __cdecl main() {
    using namespace openrac::gl;
    openrac::d3d9_gl::set_screen(64, 64);

    glViewport(0, 0, 64, 64);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(1.0f, 0.0f, 0.0f, 1.0f); // red
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glFinish();

    std::vector<std::uint8_t> rgba(64 * 64 * 4);
    glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

    const std::uint8_t* center = &rgba[(32 * 64 + 32) * 4];
    char buf[160];
    sprintf(buf, "d3d9_gl smoke: center rgba=(%u,%u,%u,%u)",
              (unsigned)center[0], (unsigned)center[1], (unsigned)center[2], (unsigned)center[3]);
    log_line(buf);

    const bool red = center[0] > 200 && center[1] < 40 && center[2] < 40;
    log_line(red ? "d3d9_gl smoke: PASS" : "d3d9_gl smoke: FAIL (readback/state)");

    // Visible on console: keep a blue frame for a moment, then exit.
    glClearColor(0.1f, 0.4f, 0.8f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glFinish();
    openrac::d3d9_gl::present();
    log_line("d3d9_gl smoke: done");
#ifdef _XBOX
    for (int i = 0; i < 120; ++i) { Sleep(16); }
#endif
    openrac::d3d9_gl::shutdown();
    XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
    return 0;
}
