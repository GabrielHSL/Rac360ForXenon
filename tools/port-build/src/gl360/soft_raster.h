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
// colour (0..255 a channel) and the texture coordinates.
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
};

// A texture as the replay hands it: 32-bit pixels, 0xAARRGGBB, a row at a time.
struct Texture {
    const std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const { return pixels != nullptr && width > 0 && height > 0; }
};

// The chip's states a draw uses, as the replay sets them.
struct DrawState {
    Texture texture{};       // sampled when `textured`
    bool textured = false;   // off: the vertex colour alone
    float alpha_test = 0.0f;  // 0: off; else the reference, the chip's units
    bool blend = false;       // source alpha over the target
};

// The depth of each pixel, drawn with the colour: 0 is nearest.
struct DepthBuffer {
    float* depth = nullptr;
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const { return depth != nullptr && width > 0 && height > 0; }
};

// Fills the target with `argb`.
void clear(Target target, std::uint32_t argb);

// Clears the depth to 1.0 (the far plane).
void clear_depth(DepthBuffer depth);

// Fills the triangle with each vertex's colour interpolated, a pixel at a time, keeping the
// nearer one (z smaller). Pixels outside the target are dropped; the state textures, tests alpha
// and blends as the chip does.
void triangle(Target target, DepthBuffer depth, const Vertex (&vertices)[3], const DrawState& state = {});

}  // namespace openrac::soft
