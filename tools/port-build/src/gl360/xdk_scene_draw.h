// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal C++03 scene draw helper for XDK D3D9 lane (uses openrac::gl contract).
#pragma once
#include "renderer/gl/gl.h"
#include <stdint.h>

namespace xdkdraw {

struct Mesh {
    const float* verts;      /* interleaved: x,y,z, s,t,q, r,g,b,a (10 floats) */
    int vcount;
    const unsigned short* idx;
    int icount;
    bool textured;
};

void begin_frame(int w, int h, float r, float g, float b, float a);
void set_texture_rgba(uint32_t tex_id_slot_ignored, const uint8_t* rgba, int w, int h);
void draw_mesh(const Mesh& m, float ox, float oy, float oz, float scale);
void end_frame_present();

} // namespace xdkdraw
