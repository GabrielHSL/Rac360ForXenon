// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The display's scaling (soft_scale.h) checked against the first implementation, kept here whole:
// the same taps and tiled layout, with the blend per channel in a loop and no kept layout, so a
// change that alters a single pixel shows. The timing of both runs after the checks.
//
//   g++ -std=c++20 -O2 tools/port-build/src/gl360/soft_scale.cpp \
//       tools/port-build/src/gl360/test_soft_scale.cpp -o /tmp/test_soft_scale
//   /tmp/test_soft_scale

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "soft_scale.h"

namespace {

using namespace openrac::replay;

void store_word(std::uint32_t* at, std::uint32_t value) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    value = __builtin_bswap32(value);
#endif
    std::memcpy(at, &value, sizeof value);
}

std::uint32_t old_blend(std::uint32_t a, std::uint32_t b, unsigned weight) {
    std::uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const std::uint32_t ca = (a >> shift) & 0xFF;
        const std::uint32_t cb = (b >> shift) & 0xFF;
        out |= ((ca * (256 - weight) + cb * weight) >> 8) << shift;
    }
    return out;
}

struct OldTap {
    int index;
    unsigned weight;
};

std::vector<OldTap> old_taps(int source, int shown) {
    std::vector<OldTap> out(static_cast<std::size_t>(shown));
    for (int i = 0; i < shown; ++i) {
        const int fixed =
            std::clamp(((2 * i + 1) * source * 256) / (2 * shown) - 128, 0, (source - 1) * 256);
        out[static_cast<std::size_t>(i)] = {fixed >> 8, static_cast<unsigned>(fixed & 0xFF)};
    }
    return out;
}

// The first implementation: the blend per channel in a loop, the taps remade each call.
void old_scale_into(
    const std::uint32_t* source,
    int source_width,
    int source_height,
    std::uint32_t* pixels,
    int width,
    int height,
    int pitch,
    float aspect
) {
    const auto pitch_texels = static_cast<std::uint32_t>(pitch);
    const Shown shown = shown_rect(width, height, aspect);
    const std::vector<OldTap> columns = old_taps(source_width, shown.width);
    const std::vector<OldTap> lines = old_taps(source_height, shown.height);
    std::vector<std::uint32_t> blended(
        static_cast<std::size_t>(source_height) * static_cast<std::size_t>(shown.width)
    );
    for (int y = 0; y < source_height; ++y) {
        const std::uint32_t* const row = source + static_cast<std::ptrdiff_t>(y) * source_width;
        std::uint32_t* const out = blended.data() + static_cast<std::ptrdiff_t>(y) * shown.width;
        for (int x = 0; x < shown.width; ++x) {
            const OldTap& tap = columns[static_cast<std::size_t>(x)];
            const int next = std::min(tap.index + 1, source_width - 1);
            out[x] = old_blend(row[tap.index], row[next], tap.weight);
        }
    }

    for (int y = 0; y < height; ++y) {
        const int line = y - shown.top;
        for (int x = 0; x < width; ++x) {
            std::uint32_t value = 0xFF000000u;
            const int column = x - shown.left;
            if (line >= 0 && line < shown.height && column >= 0 && column < shown.width) {
                const OldTap& down = lines[static_cast<std::size_t>(line)];
                const int below = std::min(down.index + 1, source_height - 1);
                const std::uint32_t* const a =
                    blended.data() + static_cast<std::ptrdiff_t>(down.index) * shown.width;
                const std::uint32_t* const b =
                    blended.data() + static_cast<std::ptrdiff_t>(below) * shown.width;
                value = old_blend(a[column], b[column], down.weight);
            }
            store_word(
                pixels
                    + tiled_offset(
                        static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), pitch_texels
                    ),
                value
            );
        }
    }
}

// A tiled surface rounds each side up to whole macro tiles (32 texels), as the GPU's own
// allocation of it does.
std::size_t surface_words(int width, int height, int pitch) {
    return static_cast<std::size_t>((pitch + 31) & ~31) * static_cast<std::size_t>((height + 31) & ~31);
}

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

// The whole display of both, for one configuration.
void compare(
    int source_width, int source_height, int width, int height, int pitch, float aspect
) {
    std::mt19937 random(1234);
    std::vector<std::uint32_t> source(
        static_cast<std::size_t>(source_width) * source_height
    );
    for (std::uint32_t& p : source) {
        p = random();
    }

    std::vector<std::uint32_t> fast(surface_words(width, height, pitch), 0xCDCDCDCDu);
    std::vector<std::uint32_t> slow(fast.size(), 0xCDCDCDCDu);

    scale_into(source.data(), source_width, source_height, fast.data(), width, height, pitch, aspect);
    old_scale_into(
        source.data(), source_width, source_height, slow.data(), width, height, pitch, aspect
    );

    std::size_t differing = 0;
    for (std::size_t i = 0; i < slow.size(); ++i) {
        differing += fast[i] != slow[i];
    }
    if (differing != 0) {
        std::fprintf(
            stderr,
            "FAIL: %dx%d into %dx%d pitch %d aspect %f: %zu words differ\n",
            source_width,
            source_height,
            width,
            height,
            pitch,
            static_cast<double>(aspect),
            differing
        );
        ++failures;
    }
}

double milliseconds(
    const std::uint32_t* source,
    int source_width,
    int source_height,
    std::uint32_t* pixels,
    int width,
    int height,
    int pitch,
    float aspect,
    bool old,
    int runs
) {
    const auto began = std::chrono::steady_clock::now();
    for (int i = 0; i < runs; ++i) {
        if (old) {
            old_scale_into(source, source_width, source_height, pixels, width, height, pitch, aspect);
        } else {
            scale_into(source, source_width, source_height, pixels, width, height, pitch, aspect);
        }
    }
    const auto ended = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(ended - began).count() / runs;
}

}  // namespace

int main() {
    // The console's sizes, both shapes, and small odd ones (a 1:1 scale too).
    compare(384, 336, 1280, 720, 1280, 16.0f / 9.0f);
    compare(384, 336, 1280, 720, 1280, 4.0f / 3.0f);
    compare(512, 416, 1280, 720, 1280, 4.0f / 3.0f);
    compare(64, 64, 64, 64, 64, 1.0f);
    compare(100, 60, 320, 200, 330, 1.0f);
    compare(2, 1, 4, 1, 4, 1.0f);

    if (failures == 0) {
        std::puts("all checks passed");
    }

    // The timing, at the console's sizes (the PC's numbers are the shape of the console's).
    constexpr int kSourceWidth = 384;
    constexpr int kSourceHeight = 336;
    constexpr int kWidth = 1280;
    constexpr int kHeight = 720;
    std::vector<std::uint32_t> source(
        static_cast<std::size_t>(kSourceWidth) * kSourceHeight, 0x80808080u
    );
    std::vector<std::uint32_t> pixels(surface_words(kWidth, kHeight, kWidth));
    const int runs = 20;
    const float aspect = 16.0f / 9.0f;
    const double old_ms = milliseconds(
        source.data(), kSourceWidth, kSourceHeight, pixels.data(), kWidth, kHeight, kWidth, aspect,
        true, runs
    );
    const double new_ms = milliseconds(
        source.data(), kSourceWidth, kSourceHeight, pixels.data(), kWidth, kHeight, kWidth, aspect,
        false, runs
    );
    std::printf(
        "%dx%d into %dx%d: old %.2f ms, new %.2f ms (%.1fx)\n",
        kSourceWidth,
        kSourceHeight,
        kWidth,
        kHeight,
        old_ms,
        new_ms,
        old_ms / new_ms
    );

    return failures == 0 ? 0 : 1;
}
