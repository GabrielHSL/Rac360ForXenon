#pragma once
// D3.5: C++03 bridge for submitting renderer draws on XDK (no direct.cpp dependency).
#include <stddef.h>
#include <stdint.h>
#include "gs_state_360.h"

namespace xdkdrawbridge {

struct Vertex {
    float x,y,z;
    float s,t,q;
    float r,g,b,a;
};

void apply_state(const gs360::DrawState360& st);
void draw_indexed_triangles(const Vertex* verts, int vcount, const uint16_t* idx, int icount);

} // namespace xdkdrawbridge
