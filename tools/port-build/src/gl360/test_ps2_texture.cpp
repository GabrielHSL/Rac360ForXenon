// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The chip's texture memory in the replay: each texel read back where the port's swizzle puts it,
// and every texel of a page in a place of its own.

#include <cstdio>
#include <vector>

#include "ps2_texture.h"
#include "renderer/direct/gs.h"
#include "renderer/textures/texture.h"

int main() {
    constexpr int kWidth = 64;
    constexpr int kHeight = 32;
    std::vector<std::uint8_t> memory(0x8000 * 2);
    const openrac::soft::ChipTexture texture{
        memory.data(), openrac::renderer::gs::kPsmct32, 0, 1, kWidth, kHeight
    };
    int failures = 0;

    // Writes each pixel's own value at its place (the swizzle, as the chip's writer).
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::uint64_t nibble =
                openrac::renderer::swizzle::nibble_address(texture.psm, x, y, texture.bp, texture.bw);
            std::uint8_t* const at = memory.data() + nibble / 2;
            const std::uint32_t value = 0xFF000000u | static_cast<std::uint32_t>(y) << 8
                | static_cast<std::uint32_t>(x);

            at[0] = static_cast<std::uint8_t>(value);
            at[1] = static_cast<std::uint8_t>(value >> 8);
            at[2] = static_cast<std::uint8_t>(value >> 16);
            at[3] = static_cast<std::uint8_t>(value >> 24);
        }
    }

    // Each pixel reads back its own value, so the read and the layout agree.
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::uint32_t value = openrac::soft::texel32(texture, x, y);
            if ((value & 0xFFFFu) != (static_cast<std::uint32_t>(y) << 8 | static_cast<std::uint32_t>(x))) {
                ++failures;
            }
        }
    }

    // And no two pixels share a place: the first 64 x 32 are one page's worth.
    std::vector<std::uint8_t> marks(0x8000 * 2);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::uint64_t byte =
                openrac::renderer::swizzle::nibble_address(texture.psm, x, y, texture.bp, texture.bw) / 2;
            if (marks[byte]) {
                ++failures;
            }
            marks[byte] = 1;
        }
    }

    // The whole picture decoded agrees with the pixel reads, row by row.
    const std::vector<std::vector<std::uint32_t>> picture = openrac::soft::decode(texture);

    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            if (picture[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)]
                != openrac::soft::texel32(texture, x, y)) {
                ++failures;
            }
        }
    }

    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
