// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software rasterizer's checks: a triangle's fill, its interpolated colour, the depth test
// and the pixels outside it.

#include <cstdio>
#include <cstring>
#include <vector>

#include "soft_gl.h"
#include "soft_raster.h"
#include "soft_vmx.h"

// The rasterizer counts fragments into these, defined by the software GL in the replay.
namespace openrac::soft {
double g_raster_fragments = 0;
double g_raster_fragments_fast = 0;
double g_raster_reason_fragments[kRasterReasonCount] = {};
unsigned g_raster_blend_seen[4] = {};
}

namespace {

int failures = 0;

void check(bool holds, const char* what) {
    if (!holds) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

// The vector kernel must give the scalar one's frame, bit for bit: the same draws run with
// g_use_vmx off and on, compared pixel by pixel and in the depth buffer.
void check_vmx_matches_scalar() {
    constexpr int kWidth = 23;  // not a multiple of 4: exercises the scalar tail
    constexpr int kHeight = 19;

    // The states the fast fill path covers: opaque, alpha blend, colour mask, depth on, off and
    // a few functions.
    const openrac::soft::Vertex triangle[3] = {
        {20.0f, 1.0f, 0.25f, 128.0f, 64.0f, 32.0f, 128.0f},
        {-2.0f, 9.0f, 0.75f, 128.0f, 64.0f, 32.0f, 128.0f},
        {11.0f, 18.0f, 0.5f, 128.0f, 64.0f, 32.0f, 128.0f},
    };
    openrac::soft::DrawState base;
    base.gl_state = true;
    base.depth_test = true;
    base.depth_func = 0x0201;  // GL_LESS
    base.depth_mask = true;

    std::vector<openrac::soft::DrawState> states;
    states.push_back(base);
    {
        openrac::soft::DrawState s = base;
        s.blend = true;
        s.blend_src = 0x0302;
        s.blend_dst = 0x0303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.depth_test = false;
        s.depth_mask = false;
        s.colour_mask[0] = false;
        s.colour_mask[2] = false;
        states.push_back(s);
    }
    {
        // The premultiplied blend (GL_ONE, GL_ONE_MINUS_SRC_ALPHA): the fast fill's other case.
        openrac::soft::DrawState s = base;
        s.blend = true;
        s.blend_src = 0x1;
        s.blend_dst = 0x303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.depth_func = 0x0203;  // GL_LEQUAL
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.depth_func = 0x0204;  // GL_GREATER
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.blend = true;
        s.blend_src = 0x0302;
        s.blend_dst = 0x0303;
        s.blend_equation = 0x8006;
        s.depth_func = 0x0206;  // GL_GEQUAL
        states.push_back(s);
    }

    for (const openrac::soft::DrawState& state : states) {
        // The same first pass (a red quad) then the triangle, with each kernel.
        std::vector<std::uint32_t> first_pixels(kWidth * kHeight);
        std::vector<float> first_depths(kWidth * kHeight);
        std::vector<std::uint32_t> second_pixels(kWidth * kHeight);
        std::vector<float> second_depths(kWidth * kHeight);

        const auto run = [&](bool vmx, std::vector<std::uint32_t>& out_pixels,
                            std::vector<float>& out_depths) {
            openrac::soft::vmx::set_use_vmx(vmx);
            const openrac::soft::Target t{out_pixels.data(), kWidth, kHeight, kWidth};
            const openrac::soft::DepthBuffer d{out_depths.data(), kWidth, kHeight};
            openrac::soft::clear(t, 0xFF102030u);
            openrac::soft::clear_depth(d);
            const openrac::soft::Vertex quad[3] = {
                {0.0f, 0.0f, 0.4f, 200.0f, 100.0f, 50.0f, 96.0f},
                {23.0f, 0.0f, 0.6f, 200.0f, 100.0f, 50.0f, 96.0f},
                {0.0f, 19.0f, 0.5f, 200.0f, 100.0f, 50.0f, 96.0f},
            };
            openrac::soft::DrawState quad_state = state;
            openrac::soft::triangle(t, d, quad, quad_state);
            openrac::soft::triangle(t, d, triangle, state);
        };

        run(false, first_pixels, first_depths);
        run(true, second_pixels, second_depths);
        openrac::soft::vmx::set_use_vmx(false);

        bool same = std::memcmp(first_pixels.data(), second_pixels.data(),
                               first_pixels.size() * sizeof(std::uint32_t)) == 0;
        int differing = 0;
        for (std::size_t i = 0; i < first_depths.size(); ++i) {
            if (first_depths[i] != second_depths[i]) {
                ++differing;
                same = false;
            }
        }
        check(same, "the vector fill matches the scalar fill (pixels and depth)");
        if (!same) {
            std::printf("  differing depth values: %d\n", differing);
        }
    }
}

// The textured vector kernel: nearest sampling with clamped coordinates and the usual blend,
// compared with the scalar path on the same draws.
void check_vmx_textured_matches_scalar() {
    constexpr int kWidth = 21;  // not a multiple of 4
    constexpr int kHeight = 17;

    // A texture whose texels and alphas vary, so the modulation and the blend weights differ.
    std::uint32_t texels[8 * 8];
    for (int i = 0; i < 64; ++i) {
        texels[i] = (static_cast<std::uint32_t>(16 + i * 3) << 24)
            | (static_cast<std::uint32_t>(20 + i * 5) << 16)
            | (static_cast<std::uint32_t>(40 + i * 7) << 8) | static_cast<std::uint32_t>(60 + i);
    }

    // Colours differ per corner: the interpolation is part of what is compared.
    const openrac::soft::Vertex triangle[3] = {
        {20.0f, 0.5f, 0.3f, 180.0f, 90.0f, 30.0f, 90.0f, 0.9f, 0.1f, 1.0f, 1.0f, 0.8f},
        {-2.0f, 8.0f, 0.6f, 40.0f, 200.0f, 120.0f, 160.0f, 0.05f, 0.5f, 1.0f, 1.0f, 0.3f},
        {10.0f, 17.0f, 0.4f, 250.0f, 10.0f, 220.0f, 30.0f, 0.5f, 0.95f, 1.0f, 1.0f, 0.6f},
    };

    openrac::soft::DrawState base;
    base.gl_state = true;
    base.textured = true;
    base.texture = {texels, 8, 8, false, true, true};
    base.combine = openrac::soft::TextureFunction::Modulate;
    base.tcc = true;
    base.depth_test = true;
    base.depth_func = 0x0203;  // GL_LEQUAL
    base.depth_mask = true;

    std::vector<openrac::soft::DrawState> states;
    states.push_back(base);
    {
        openrac::soft::DrawState s = base;
        s.blend = true;
        s.blend_src = 0x0302;
        s.blend_dst = 0x0303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.tcc = false;
        s.blend = true;
        s.blend_src = 0x0302;
        s.blend_dst = 0x0303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.fog = true;
        s.fog_colour[0] = 30;
        s.fog_colour[1] = 40;
        s.fog_colour[2] = 50;
        s.blend = true;
        s.blend_src = 0x0302;
        s.blend_dst = 0x0303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        openrac::soft::DrawState s = base;
        s.depth_test = false;
        s.depth_mask = false;
        s.colour_mask[1] = false;
        states.push_back(s);
    }
    {
        // The premultiplied blend, the case the title's picture draws with.
        openrac::soft::DrawState s = base;
        s.blend = true;
        s.blend_src = 0x1;
        s.blend_dst = 0x303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        // Untextured, with the colours interpolated across the triangle.
        openrac::soft::DrawState s = base;
        s.textured = false;
        s.blend = true;
        s.blend_src = 0x0302;
        s.blend_dst = 0x0303;
        s.blend_equation = 0x8006;
        states.push_back(s);
    }
    {
        // The alpha test, both passes of the double draw.
        openrac::soft::DrawState s = base;
        s.alpha_test_compare = 5;  // GL_GEQUAL
        s.alpha_ref = 96.0f;
        states.push_back(s);
        s.alpha_keep_failing = true;
        states.push_back(s);
    }
    {
        // The shader's source scale, each form the scalar path has.
        openrac::soft::DrawState s = base;
        s.source_scale = 1;
        states.push_back(s);
        s.source_scale = 2;
        s.source_fix = 0.5f;
        states.push_back(s);
        s.source_scale = 5;
        states.push_back(s);
    }
    {
        // Bilinear filtering, and coordinates that wrap.
        openrac::soft::DrawState s = base;
        s.texture.linear = true;
        states.push_back(s);
        s.texture.linear = false;
        s.texture.clamp_s = false;
        s.texture.clamp_t = false;
        states.push_back(s);
    }

    for (const openrac::soft::DrawState& state : states) {
        std::vector<std::uint32_t> first_pixels(kWidth * kHeight);
        std::vector<float> first_depths(kWidth * kHeight);
        std::vector<std::uint32_t> second_pixels(kWidth * kHeight);
        std::vector<float> second_depths(kWidth * kHeight);

        const auto run = [&](bool vmx, std::vector<std::uint32_t>& out_pixels,
                            std::vector<float>& out_depths) {
            openrac::soft::vmx::set_use_vmx(vmx);
            const openrac::soft::Target t{out_pixels.data(), kWidth, kHeight, kWidth};
            const openrac::soft::DepthBuffer d{out_depths.data(), kWidth, kHeight};
            openrac::soft::clear(t, 0xFF203040u);
            openrac::soft::clear_depth(d);
            openrac::soft::triangle(t, d, triangle, state);
        };

        run(false, first_pixels, first_depths);
        run(true, second_pixels, second_depths);
        openrac::soft::vmx::set_use_vmx(false);

        int differing = 0;
        for (std::size_t i = 0; i < first_pixels.size(); ++i) {
            if (first_pixels[i] != second_pixels[i]) {
                if (differing < 5) {
                    std::printf("  pixel %zu (%d,%d): scalar %08x vector %08x\n", i,
                                static_cast<int>(i % kWidth), static_cast<int>(i / kWidth),
                                first_pixels[i], second_pixels[i]);
                }
                ++differing;
            }
        }
        int differing_depth = 0;
        for (std::size_t i = 0; i < first_depths.size(); ++i) {
            if (first_depths[i] != second_depths[i]) ++differing_depth;
        }
        check(differing == 0 && differing_depth == 0,
              "the vector textured fill matches the scalar one (pixels and depth)");
        if (differing != 0) {
            for (std::size_t i = 0; i < first_pixels.size(); ++i) {
                if (first_pixels[i] != second_pixels[i]) {
                    std::printf("  first at %zu: scalar %08x vector %08x\n", i,
                                first_pixels[i], second_pixels[i]);
                    break;
                }
            }
        }
        if (differing != 0 || differing_depth != 0) {
            std::printf("  differing pixels: %d, depth: %d\n", differing, differing_depth);
        }
    }
}

}  // namespace

int main() {
    constexpr int kWidth = 16;
    constexpr int kHeight = 16;
    std::vector<std::uint32_t> pixels(kWidth * kHeight);
    std::vector<float> depths(kWidth * kHeight);
    const openrac::soft::Target target{pixels.data(), kWidth, kHeight, kWidth};
    const openrac::soft::DepthBuffer depth{depths.data(), kWidth, kHeight};

    openrac::soft::clear(target, 0xFF000000u);
    openrac::soft::clear_depth(depth);
    check(pixels[0] == 0xFF000000u, "the clear colour");

    // A triangle over the middle: red at the top, green left, blue right, at z 0.5.
    const openrac::soft::Vertex first[3] = {
        {8.0f, 2.0f, 0.5f, 255.0f, 0.0f, 0.0f, 255.0f},
        {2.0f, 14.0f, 0.5f, 0.0f, 255.0f, 0.0f, 255.0f},
        {14.0f, 14.0f, 0.5f, 0.0f, 0.0f, 255.0f, 255.0f},
    };
    openrac::soft::triangle(target, depth, first);

    // A pixel in the middle of it is filled (not the clear colour), opaque.
    const std::uint32_t middle = pixels[8 * kWidth + 8];
    check(middle != 0xFF000000u, "a pixel inside the triangle is filled");
    check((middle >> 24) == 0xFFu, "the filled pixel is opaque");

    // A pixel outside it keeps the clear colour.
    check(pixels[0] == 0xFF000000u, "a pixel outside keeps the clear colour");

    // A nearer triangle (z 0.1) covers the middle with a known colour.
    const openrac::soft::Vertex nearer[3] = {
        {8.0f, 2.0f, 0.1f, 10.0f, 20.0f, 30.0f, 255.0f},
        {2.0f, 14.0f, 0.1f, 10.0f, 20.0f, 30.0f, 255.0f},
        {14.0f, 14.0f, 0.1f, 10.0f, 20.0f, 30.0f, 255.0f},
    };
    openrac::soft::triangle(target, depth, nearer);
    check(pixels[8 * kWidth + 8] == 0xFF0A141Eu, "the nearer triangle wins the depth test");

    // A farther one (z 0.9) does not.
    openrac::soft::Vertex farther[3] = {nearer[0], nearer[1], nearer[2]};
    for (openrac::soft::Vertex& v : farther) {
        v.z = 0.9f;
        v.r = 200.0f;
    }
    openrac::soft::triangle(target, depth, farther);
    check(pixels[8 * kWidth + 8] == 0xFF0A141Eu, "the farther triangle is rejected");

    // A textured triangle, with a texture of 0x80 (one unit, so modulate keeps the colour).
    const std::uint32_t texels[4] = {0xFF808080u, 0xFF808080u, 0xFF808080u, 0xFF808080u};
    openrac::soft::DrawState textured;

    textured.textured = true;
    textured.texture = {texels, 2, 2};
    openrac::soft::clear(target, 0xFF000000u);
    openrac::soft::clear_depth(depth);
    const openrac::soft::Vertex whole[3] = {
        {0.0f, 0.0f, 0.5f, 100.0f, 0.0f, 0.0f, 255.0f, 0.25f, 0.25f},
        {0.0f, 16.0f, 0.5f, 100.0f, 0.0f, 0.0f, 255.0f, 0.25f, 0.25f},
        {16.0f, 16.0f, 0.5f, 100.0f, 0.0f, 0.0f, 255.0f, 0.25f, 0.25f},
    };
    openrac::soft::triangle(target, depth, whole, textured);
    check(((pixels[8 * kWidth + 8] >> 16) & 0xFF) == 100u, "a textured pixel keeps the modulated colour");

    // The alpha test: a pixel below the reference writes nothing.
    openrac::soft::clear(target, 0xFF000000u);
    openrac::soft::clear_depth(depth);
    openrac::soft::DrawState tested;

    tested.alpha_test = 200.0f;
    const openrac::soft::Vertex faint[3] = {
        {0.0f, 0.0f, 0.5f, 255.0f, 0.0f, 0.0f, 128.0f, 0.0f, 0.0f},
        {0.0f, 16.0f, 0.5f, 255.0f, 0.0f, 0.0f, 128.0f, 0.0f, 0.0f},
        {16.0f, 16.0f, 0.5f, 255.0f, 0.0f, 0.0f, 128.0f, 0.0f, 0.0f},
    };
    openrac::soft::triangle(target, depth, faint, tested);
    check(pixels[8 * kWidth + 8] == 0xFF000000u, "the alpha test rejects a faint pixel");

    // The blend: half alpha of white over black is half grey.
    openrac::soft::clear(target, 0xFF000000u);
    openrac::soft::clear_depth(depth);
    openrac::soft::DrawState blended;

    blended.blend = true;
    openrac::soft::triangle(target, depth, faint, blended);
    check(((pixels[8 * kWidth + 8] >> 16) & 0xFF) >= 120u, "the blend mixes with the target");

    // Perspective: with v0 at twice the depth, a pixel near the middle takes less of its colour
    // than the flat interpolation would give (1/3 of it: 85).
    openrac::soft::clear(target, 0xFF000000u);
    openrac::soft::clear_depth(depth);
    const openrac::soft::Vertex perspective[3] = {
        {0.0f, 0.0f, 0.5f, 255.0f, 0.0f, 0.0f, 255.0f, 0.0f, 0.0f, 2.0f},
        {12.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 255.0f, 0.0f, 0.0f, 1.0f},
        {0.0f, 12.0f, 0.5f, 0.0f, 0.0f, 0.0f, 255.0f, 0.0f, 0.0f, 1.0f},
    };
    openrac::soft::triangle(target, depth, perspective);
    const std::uint32_t near_middle = (pixels[4 * kWidth + 4] >> 16) & 0xFF;
    check(near_middle < 70u && near_middle > 30u, "the perspective weights take less of the far colour");

    check_vmx_matches_scalar();
    check_vmx_textured_matches_scalar();

    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
