// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The display's scaling for the 360 replay (soft_scale.h): a 0xAARRGGBB picture scaled into the
// display's Xenos tiled front buffer, bilinearly, centred with black sides. The taps and the tiled
// offsets depend only on the sizes, so they are made once and kept across frames; each pixel's
// blend is two packed multiplies (16-bit lanes hold two 8-bit channels without carrying).

#include "soft_scale.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

namespace openrac::replay {
namespace {

// The Xenos tiled layout of a 32-bit surface, from xenia:src/xenia/gpu/texture_address.h:174-238
// by way of the xsdk (src/tiled.c), rewritten here for positive coordinates:
//
// Copyright (c) 2015, Ben Vanik. All rights reserved. Redistribution and use in source and
// binary forms, with or without modification, are permitted provided that the copyright notice,
// this list of conditions and the disclaimer are kept. Neither the name of the project nor the
// names of its contributors may be used to endorse derived products. The software is provided
// "as is", without warranty of any kind, express or implied.
constexpr unsigned kMacroTileLog2 = 5;
constexpr unsigned kMacroTileTexels = 1u << kMacroTileLog2;
constexpr unsigned kMacroTileBlocksLog2 = 6;

// Spreads the offset's bits around the bank, pipe and row bits.
std::uint32_t combine(
    std::uint32_t outer_inner_bytes, std::uint32_t bank, std::uint32_t pipe, std::uint32_t y_lsb
) {
    return y_lsb << 4 | pipe << 6 | bank << 11 | (outer_inner_bytes & 0xFu)
        | (outer_inner_bytes >> 4 & 1u) << 5 | (outer_inner_bytes >> 5 & 7u) << 8
        | (outer_inner_bytes >> 8) << 12;
}

// The display's words go to the GPU little-endian, as the console's memory has the game's data;
// the host may be big-endian (the 360) or little-endian (the PC).
inline void store_word(std::uint32_t* at, std::uint32_t value) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    value = __builtin_bswap32(value);
#endif
    std::memcpy(at, &value, sizeof value);
}

// One 0xAARRGGBB pixel between two others: `weight` of `b` (0..256) over `a`, each channel. Two
// 16-bit lanes hold two channels each: a lane's largest sum is 255 * 256, below 0x10000, so it
// never carries into the other.
inline std::uint32_t blend(std::uint32_t a, std::uint32_t b, unsigned weight) {
    const std::uint32_t under = 256u - weight;
    const std::uint32_t red_blue =
        ((((a & 0x00FF00FFu) * under) + ((b & 0x00FF00FFu) * weight)) >> 8) & 0x00FF00FFu;
    const std::uint32_t alpha_green =
        ((((a >> 8) & 0x00FF00FFu) * under) + (((b >> 8) & 0x00FF00FFu) * weight))
        & 0xFF00FF00u;
    return red_blue | alpha_green;
}

// One destination pixel's source: a texel and the weight (0..256) of the next.
struct Tap {
    int index;
    unsigned weight;
};

// The taps of `shown` destination pixels from `source` texels: pixel centres mapped, edges
// clamped.
std::vector<Tap> taps(int source, int shown) {
    std::vector<Tap> out(static_cast<std::size_t>(shown));
    for (int i = 0; i < shown; ++i) {
        // The centre of destination pixel i in source texels, in 1/256ths, clamped to the edges.
        const int fixed = std::clamp(
            ((2 * i + 1) * source * 256) / (2 * shown) - 128, 0, (source - 1) * 256
        );
        out[static_cast<std::size_t>(i)] = {fixed >> 8, static_cast<unsigned>(fixed & 0xFF)};
    }
    return out;
}

// What the sizes decide, made once and kept: the picture's place, the taps and each display
// pixel's tiled word offset.
struct Layout {
    int width = -1;
    int height = -1;
    int pitch = -1;
    int source_width = -1;
    int source_height = -1;
    float aspect = 0.0f;
    Shown shown;
    std::vector<Tap> columns;
    std::vector<Tap> lines;
    std::vector<std::uint32_t> offsets;  // `width` per display line
};

// Returns the layout for these sizes, made the first time and after any change.
const Layout& layout(
    int source_width, int source_height, int width, int height, int pitch, float aspect
) {
    static Layout kept;

    if (kept.width == width && kept.height == height && kept.pitch == pitch
        && kept.source_width == source_width && kept.source_height == source_height
        && kept.aspect == aspect) {
        return kept;
    }

    kept = Layout{};
    kept.width = width;
    kept.height = height;
    kept.pitch = pitch;
    kept.source_width = source_width;
    kept.source_height = source_height;
    kept.aspect = aspect;
    kept.shown = shown_rect(width, height, aspect);
    kept.columns = taps(source_width, kept.shown.width);
    kept.lines = taps(source_height, kept.shown.height);
    kept.offsets.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            kept.offsets[static_cast<std::size_t>(y) * width + x] = tiled_offset(
                static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y),
                static_cast<std::uint32_t>(pitch)
            );
        }
    }
    return kept;
}

}  // namespace

std::uint32_t tiled_offset(std::uint32_t x, std::uint32_t y, std::uint32_t pitch_texels) {
    constexpr unsigned kBytesPerTexelLog2 = 2;  // 32-bit words
    const std::uint32_t outer_blocks =
        ((y >> kMacroTileLog2) * (pitch_texels >> kMacroTileLog2) + (x >> kMacroTileLog2))
        << kMacroTileBlocksLog2;
    const std::uint32_t inner_blocks = (y >> 1 & 7u) << 3 | (x & 7u);
    const std::uint32_t bank = y >> 4 & 1u;
    const std::uint32_t pipe = (x >> 3 & 3u) ^ (y >> 3 & 1u) << 1;
    return combine(
               (outer_blocks | inner_blocks) << kBytesPerTexelLog2, bank, pipe, y & 1u
           )
        >> kBytesPerTexelLog2;
}

Shown shown_rect(int width, int height, float aspect) {
    const float scale = std::min(static_cast<float>(width) / aspect, static_cast<float>(height));
    Shown shown;
    shown.width = std::min(static_cast<int>(aspect * scale), width);
    shown.height = std::min(static_cast<int>(scale), height);
    shown.left = (width - shown.width) / 2;
    shown.top = (height - shown.height) / 2;
    return shown;
}

void scale_into(
    const std::uint32_t* source,
    int source_width,
    int source_height,
    std::uint32_t* pixels,
    int width,
    int height,
    int pitch,
    float aspect
) {
    const Layout& l = layout(source_width, source_height, width, height, pitch, aspect);
    const Shown& shown = l.shown;

    // Each source line blended across once, reused by the two lines every display line takes.
    static std::vector<std::uint32_t> blended;
    blended.resize(static_cast<std::size_t>(source_height) * static_cast<std::size_t>(shown.width));
    for (int y = 0; y < source_height; ++y) {
        const std::uint32_t* const row = source + static_cast<std::ptrdiff_t>(y) * source_width;
        std::uint32_t* const out = blended.data() + static_cast<std::ptrdiff_t>(y) * shown.width;
        for (int x = 0; x < shown.width; ++x) {
            const Tap& tap = l.columns[static_cast<std::size_t>(x)];
            const int next = std::min(tap.index + 1, source_width - 1);
            out[x] = tap.weight == 0 ? row[tap.index] : blend(row[tap.index], row[next], tap.weight);
        }
    }

    // Each display line from the two source lines it falls between; outside the picture, black.
    for (int y = 0; y < height; ++y) {
        const std::uint32_t* const offsets =
            l.offsets.data() + static_cast<std::ptrdiff_t>(y) * width;
        const int line = y - shown.top;

        // A line above or below the picture is all black.
        if (line < 0 || line >= shown.height) {
            for (int x = 0; x < width; ++x) {
                store_word(pixels + offsets[x], 0xFF000000u);
            }
            continue;
        }

        const Tap& down = l.lines[static_cast<std::size_t>(line)];
        const int below = std::min(down.index + 1, source_height - 1);
        const std::uint32_t* const a = blended.data() + static_cast<std::ptrdiff_t>(down.index) * shown.width;
        const std::uint32_t* const b = blended.data() + static_cast<std::ptrdiff_t>(below) * shown.width;

        // The black sides, then the picture, then the other side.
        for (int x = 0; x < shown.left; ++x) {
            store_word(pixels + offsets[x], 0xFF000000u);
        }
        for (int x = 0; x < shown.width; ++x) {
            const std::uint32_t value =
                down.weight == 0 ? a[x] : blend(a[x], b[x], down.weight);
            store_word(pixels + offsets[shown.left + x], value);
        }
        for (int x = shown.left + shown.width; x < width; ++x) {
            store_word(pixels + offsets[x], 0xFF000000u);
        }
    }
}

}  // namespace openrac::replay
