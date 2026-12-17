// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software rasterizer's first pass (soft_raster.h).

#include "soft_raster.h"

#include <algorithm>
#include <cmath>

namespace openrac::soft {
namespace {

// The edge function of the half-plane from a to b: positive on one side of the line.
float edge(const Vertex& a, const Vertex& b, float x, float y) {
    return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}

// Clamps a channel of the chip's units to a byte.
std::uint8_t channel(float value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f));
}

}  // namespace

void clear(Target target, std::uint32_t argb) {
    if (!target.valid()) {
        return;
    }

    for (int y = 0; y < target.height; ++y) {
        std::fill_n(target.pixels + static_cast<std::ptrdiff_t>(y) * target.pitch_pixels, target.width, argb);
    }
}

void clear_depth(DepthBuffer depth) {
    if (!depth.valid()) {
        return;
    }

    std::fill_n(depth.depth, static_cast<std::size_t>(depth.width) * depth.height, 1.0f);
}

void triangle(Target target, DepthBuffer depth, const Vertex (&v)[3], const DrawState& state) {
    if (!target.valid() || !depth.valid()) {
        return;
    }

    // The signed area, twice: its sign says which winding this is (the chip draws both).
    const float area = edge(v[0], v[1], v[2].x, v[2].y);

    // A degenerate triangle covers no pixel.
    if (area == 0.0f) {
        return;
    }

    // The box the triangle covers, cut to the target.
    const float min_x = std::min({v[0].x, v[1].x, v[2].x});
    const float max_x = std::max({v[0].x, v[1].x, v[2].x});
    const float min_y = std::min({v[0].y, v[1].y, v[2].y});
    const float max_y = std::max({v[0].y, v[1].y, v[2].y});
    const int x0 = std::max(0, static_cast<int>(std::floor(min_x)));
    const int x1 = std::min(target.width - 1, static_cast<int>(std::ceil(max_x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(min_y)));
    const int y1 = std::min(target.height - 1, static_cast<int>(std::ceil(max_y)));

    // Each pixel's centre, weighted by the three edge functions.
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            float w0 = edge(v[1], v[2], px, py) / area;
            float w1 = edge(v[2], v[0], px, py) / area;
            float w2 = edge(v[0], v[1], px, py) / area;

            // Inside when no weight is negative (the sign of the area already taken out).
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) {
                continue;
            }

            const float z = w0 * v[0].z + w1 * v[1].z + w2 * v[2].z;
            const std::size_t at = static_cast<std::size_t>(y) * depth.width + x;

            // The chip's test: a smaller z is nearer, equal keeps the first.
            if (z >= depth.depth[at]) {
                continue;
            }
            depth.depth[at] = z;

            // Perspective-correct: the weights are over 1/w, then divided by their sum.
            const float inv_w = w0 / v[0].w + w1 / v[1].w + w2 / v[2].w;
            const float k0 = w0 / v[0].w / inv_w, k1 = w1 / v[1].w / inv_w, k2 = w2 / v[2].w / inv_w;

            float r = k0 * v[0].r + k1 * v[1].r + k2 * v[2].r;
            float g = k0 * v[0].g + k1 * v[1].g + k2 * v[2].g;
            float b = k0 * v[0].b + k1 * v[1].b + k2 * v[2].b;
            float a = k0 * v[0].a + k1 * v[1].a + k2 * v[2].a;

            // The chip's texture function: modulate, 0x80 a unit.
            if (state.textured && state.texture.valid()) {
                const float u = k0 * v[0].u + k1 * v[1].u + k2 * v[2].u;
                const float vv = k0 * v[0].v + k1 * v[1].v + k2 * v[2].v;
                const int tx = std::clamp(static_cast<int>(u * static_cast<float>(state.texture.width)), 0,
                                         state.texture.width - 1);
                const int ty = std::clamp(static_cast<int>(vv * static_cast<float>(state.texture.height)), 0,
                                         state.texture.height - 1);
                const std::uint32_t texel = state.texture.pixels[ty * state.texture.width + tx];
                r = r * static_cast<float>((texel >> 16) & 0xFF) / 128.0f;
                g = g * static_cast<float>((texel >> 8) & 0xFF) / 128.0f;
                b = b * static_cast<float>(texel & 0xFF) / 128.0f;
                a = a * static_cast<float>(texel >> 24) / 128.0f;
            }

            // The alpha test: a pixel failing it writes nothing.
            if (state.alpha_test != 0.0f && !(a >= state.alpha_test)) {
                continue;
            }

            const std::uint32_t source = static_cast<std::uint32_t>(channel(a)) << 24
                | static_cast<std::uint32_t>(channel(r)) << 16
                | static_cast<std::uint32_t>(channel(g)) << 8 | channel(b);
            std::uint32_t& pixel = target.pixels[static_cast<std::ptrdiff_t>(y) * target.pitch_pixels + x];
            if (state.blend) {
                const std::uint32_t alpha = channel(a);
                const auto mix = [alpha](std::uint32_t src, std::uint32_t dst, unsigned shift) {
                    const std::uint32_t s = (src >> shift) & 0xFFu;
                    const std::uint32_t d = (dst >> shift) & 0xFFu;
                    return std::min((s * alpha + d * (255u - alpha)) / 255u, 255u);
                };
                pixel = mix(source, pixel, 24) << 24 | mix(source, pixel, 16) << 16
                    | mix(source, pixel, 8) << 8 | mix(source, pixel, 0);
            } else {
                pixel = source;
            }
        }
    }
}

}  // namespace openrac::soft
