// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal C++03 scene draw helper for XDK D3D9 lane (uses openrac::gl + gs_state_360).
#pragma once
#include "renderer/gl/gl.h"
#include "gs_state_360.h"
#include <stdint.h>
#include <stddef.h>

namespace xdkdraw {

struct Mesh {
    const float* verts;      /* interleaved: x,y,z, s,t,q, r,g,b,a (10 floats) */
    int vcount;
    const unsigned short* idx;
    int icount;
};

void begin_frame(int w, int h, float r, float g, float b, float a);
void set_matrix_identity();
void set_matrix(const float m16[16]);
/* Draw mesh as-is (verts already in clip/world-space expected by current shader). */
void draw_mesh(const Mesh& m, bool textured, const gs360::Blend& blend, const gs360::AlphaTest& at);
/* Convenience: draw with default state. */
void draw_mesh_simple(const Mesh& m, bool textured);
void end_frame_present();

} // namespace xdkdraw
