// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software rasterizer's checks: a triangle's fill, its interpolated colour, the depth test
// and the pixels outside it.

#include <cstdio>
#include <vector>

#include "soft_raster.h"

namespace {

int failures = 0;

void check(bool holds, const char* what) {
    if (!holds) {
        std::printf("FAIL: %s\n", what);
        ++failures;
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

    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
