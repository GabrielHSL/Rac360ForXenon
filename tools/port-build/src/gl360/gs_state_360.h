#pragma once
// C++03 GS/draw-state mapping for XDK D3D9 lane.
// Minimal equivalent of port renderer draw_state/direct GS state.
#include <stdint.h>

namespace gs360 {

enum BlendMode {
    BLEND_OPAQUE = 0,
    BLEND_MIX = 1,
    BLEND_ADD = 2,
    BLEND_SUBTRACT = 3,
    BLEND_MULTIPLY = 4,
    BLEND_DESTINATION = 5
};

struct Blend {
    unsigned mode; /* BlendMode */
};

struct AlphaTest {
    bool enable;
    unsigned func; /* GL_NEVER/LESS/EQUAL/LEQUAL/GREATER/NOTEQUAL/GEQUAL/ALWAYS */
    float ref;     /* 0..1 */
    bool keep_fail; /* true keep, false discard */
};

struct Depth {
    bool enable;
    bool write;
    unsigned func; /* GL_LESS/LEQUAL/GEQUAL/GREATER/EQUAL/NOTEQUAL/ALWAYS/NEVER */
};

struct Scissor {
    bool enable;
    int x, y, w, h;
};

struct ColorMask {
    bool r,g,b,a;
};

struct TextureState {
    bool enabled;
    int tcc; /* 0=RGB,1=RGBA */
    int tfx; /* 0=MODULATE,1=DECAL,2=HIGHLIGHT,3=HIGHLIGHT2 */
    float alpha_scale;
};

struct DrawState360 {
    Blend blend;
    AlphaTest alpha;
    Depth depth;
    Scissor scissor;
    ColorMask color_mask;
    TextureState tex;
    bool fog_enable;

    DrawState360() {
        blend.mode = BLEND_OPAQUE;
        alpha.enable = false; alpha.func = 0; alpha.ref = 0.0f; alpha.keep_fail = false;
        depth.enable = true; depth.write = true; depth.func = 0;
        scissor.enable = false; scissor.x = scissor.y = 0; scissor.w = 1280; scissor.h = 720;
        color_mask.r = color_mask.g = color_mask.b = color_mask.a = true;
        tex.enabled = false; tex.tcc = 0; tex.tfx = 0; tex.alpha_scale = 1.0f;
        fog_enable = false;
    }
};

void apply_blend(const Blend& b);
void apply_alpha_test(const AlphaTest& at);
void apply_depth(const Depth& d);
void apply_scissor(const Scissor& s);
void apply_color_mask(const ColorMask& m);
void apply_texture(const TextureState& t);
void apply_draw_state(const DrawState360& s);

/* helpers to build from raw GS-like values */
Blend blend_from_mode(unsigned mode);
AlphaTest alpha_test_from_gs(bool enable, unsigned method, unsigned ref_0_255, bool keep_fail);

} // namespace gs360
