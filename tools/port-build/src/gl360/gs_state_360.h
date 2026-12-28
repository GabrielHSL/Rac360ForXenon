// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal C++03 GS-state -> openrac::gl mapping for the XDK D3D9 lane.
// Inspired by port/renderer/direct/direct.cpp (GS state application), simplified.
#pragma once
#include <stdint.h>

namespace gs360 {

struct Blend {
    unsigned mode; /* 0=off, 1=alpha, 2=additive */
};
struct AlphaTest {
    bool enable;
    unsigned method; /* GL_NEVER/LESS/EQUAL/LEQUAL/GREATER/NOTEQUAL/GEQUAL/ALWAYS values passed as int */
    float ref;       /* 0..1 */
    bool keep_fail;  /* true = discard failing fragments */
};
struct Depth {
    bool enable;
    bool write;
};
struct Scissor {
    bool enable;
    int x,y,w,h;
};

void apply_blend(const Blend& b);
void apply_alpha_test(const AlphaTest& at);
void apply_depth(const Depth& d);
void apply_scissor(const Scissor& s);
void apply_texture(bool textured, int tcc, int tfx, float tex_alpha_scale);

} // namespace gs360
