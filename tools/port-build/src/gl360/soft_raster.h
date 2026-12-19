// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software rasterizer of the 360 replay (docs/10-arquitetura/RENDERER-360.md): the draws the
// port's GS interpreter makes, filled into the frame the display shows. It starts with what the
// game draws first - triangles with an interpolated colour and a depth test - and grows toward
// the chip's states (textures, blend, alpha test). On the PC it is the reference the OpenGL build
// is compared with; on the 360 it is the first renderer, before the Xenos one.

#pragma once

#include <cstdint>

namespace openrac::soft {

// A frame to draw into: 32-bit pixels, 0xAARRGGBB, `pitch_pixels` a row.
struct Target {
    std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int pitch_pixels = 0;

    [[nodiscard]] bool valid() const {
        return pixels != nullptr && width > 0 && height > 0 && pitch_pixels >= width;
    }
};

// One vertex as the replay gives it: a window position (x right, y down, z in [0, 1]), the chip's
// colour (0..255 a channel), the texture coordinates and the fog term.
struct Vertex {
    float x = 0;
    float y = 0;
    float z = 0;
    float r = 0;
    float g = 0;
    float b = 0;
    float a = 0;
    float u = 0;
    float v = 0;
    float w = 1;  // the perspective divisor: the chip interpolates with 1/w
    float q = 1;  // the texture coordinates' divisor: the chip divides S/Q, T/Q a pixel
    float fog = 1;
    // The scene mesh's attributes (soft_gl.cpp's mesh vertex shader): the world normal, the
    // fog term times the clip w and that w (their ratio is fog in screen space, as the GS does),
    // and the flat per-primitive lit/glow flags of the provoking vertex.
    float nx = 0;
    float ny = 0;
    float nz = 0;
    float fog_w0 = 0;
    float fog_w1 = 1;
    float lit = 0;
    float glow = 0;
    // The effects' vertex colour is the chip's, times the clip w (effect.vert): the fragment
    // divides by this interpolated w to shade linearly on the screen.
    float colour_w = 1;
};

// A texture as the replay hands it: 32-bit pixels, 0xAARRGGBB, a row at a time.
struct Texture {
    const std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    bool linear = false;     // GL_LINEAR, else nearest
    bool clamp_s = false;    // GL_CLAMP_TO_EDGE, else repeat
    bool clamp_t = false;

    [[nodiscard]] bool valid() const { return pixels != nullptr && width > 0 && height > 0; }
};

// The chip's texture function (the direct shader's tfx).
enum class TextureFunction {
    Modulate = 0,
    Decal = 1,
    Highlight = 2,
    Highlight2 = 3
};

// The chip's states a draw uses, as the replay sets them.
struct DrawState {
    Texture texture{};       // sampled when `textured`
    Texture field{};         // unit 1: the distance field of native glyphs
    bool textured = false;   // off: the vertex colour alone
    float alpha_test = 0.0f;  // 0: off; else the reference, the chip's units
    bool blend = false;       // source alpha over the target

    // The scene mesh's fragment controls (soft_gl.cpp's draw_state), read when `program` is 2
    // (solid static colour) or 3 (alpha static colour).
    struct Mesh {
        float material_colour[4] = {1, 1, 1, 1};
        int cutout = 0;
        int lighting = 0;
        float fog_colour[4] = {0, 0, 0, 0};  // RGB 0..1; w = 1 when fog is on
        int translucent_pass = 0;
        int glow_pass = 0;
        int glow_split = 0;
        int opacity_split = 0;
        int effect_pass = 0;
        float effect_reference = 0.0f;
        int effect_additive = 0;
    } mesh;

    // The fragment program the draw runs: 0 is the replay's direct shader, 1 the scene's sky
    // (viewer/shaders/sky.frag: the texel times the vertex colour times the tint).
    int program = 0;
    float sky_tint[3] = {1, 1, 1};

    // The 360 replay's GL state. When `gl_state` is set the fields below are read, as the GL
    // fixed function and the direct shader read them; the three above keep their first meaning
    // otherwise (the tests of the first pass).
    bool gl_state = false;
    bool tcc = false;                          // the texture's alpha is the alpha
    TextureFunction combine = TextureFunction::Modulate;
    float tex_alpha_scale = 1.0f;               // 1: the chip's units; 0.5: 0..255
    int distance_field = 0;
    int sharpen_alpha = 0;
    int alpha_test_compare = 0;                 // GL's compare enum (2..7), 0 off
    float alpha_ref = 0.0f;
    bool alpha_keep_failing = false;            // the second pass of the double draw
    bool fog = false;
    // The effect renderer's draw: the direct fragment, its colour divided by the interpolated w.
    bool effect = false;
    float fog_colour[3] = {0, 0, 0};            // 0..255
    int source_scale = 0;                      // direct.frag's source_scale
    float source_fix = 0.0f;
    // GL's blend: factors by enum, the equation and the constant colour.
    unsigned blend_src = 1;        // GL_ONE
    unsigned blend_dst = 0;        // GL_ZERO
    unsigned blend_src_alpha = 1;
    unsigned blend_dst_alpha = 0;
    unsigned blend_equation = 0x8006;  // GL_FUNC_ADD
    float blend_colour[4] = {0, 0, 0, 0};
    bool colour_mask[4] = {true, true, true, true};
    bool depth_test = true;
    unsigned depth_func = 0x0201;  // GL_LESS
    bool depth_mask = true;
    // GL's stencil test and its operations, per face (index 0 front, 1 back): the shadow
    // volumes count their surfaces here.
    bool stencil_test = false;
    unsigned stencil_func = 0x0207;  // GL_ALWAYS
    int stencil_ref = 0;
    unsigned stencil_value_mask = 0xFF;
    unsigned stencil_write_mask = 0xFF;
    unsigned stencil_sfail[2] = {0x1E00, 0x1E00};   // GL_KEEP
    unsigned stencil_dpfail[2] = {0x1E00, 0x1E00};  // GL_KEEP
    unsigned stencil_dppass[2] = {0x1E00, 0x1E00};  // GL_KEEP
};

// The depth of each pixel, drawn with the colour: 0 is nearest.
struct DepthBuffer {
    float* depth = nullptr;
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const { return depth != nullptr && width > 0 && height > 0; }
};

// The stencil of each pixel, drawn with the colour and depth (the shadow volumes' count).
struct StencilBuffer {
    std::uint8_t* stencil = nullptr;
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const { return stencil != nullptr && width > 0 && height > 0; }
};

// Fills the target with `argb`.
void clear(Target target, std::uint32_t argb);

// Clears the depth to 1.0 (the far plane).
void clear_depth(DepthBuffer depth);

// Fills the triangle with each vertex's colour interpolated, a pixel at a time, keeping the
// nearer one (z smaller). Pixels outside the target are dropped; the state textures, tests alpha
// and blends as the chip does. With a stencil buffer the stencil test runs first, its operations
// those of `front_facing`'s face; a fragment the test (or the depth test) rejects is not drawn.
void triangle(
    Target target, DepthBuffer depth, const Vertex (&vertices)[3], const DrawState& state = {},
    StencilBuffer stencil = {}, bool front_facing = true
);

}  // namespace openrac::soft
