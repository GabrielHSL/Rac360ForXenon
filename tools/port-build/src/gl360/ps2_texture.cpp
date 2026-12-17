// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The chip's texture memory for the software replay (ps2_texture.h).

#include "ps2_texture.h"

#include "renderer/textures/texture.h"

namespace openrac::soft {

std::uint32_t texel32(const ChipTexture& texture, int x, int y) {
    // Outside the picture, or no memory to read: nothing.
    if (!texture.valid() || x < 0 || y < 0 || x >= texture.width || y >= texture.height) {
        return 0;
    }

    // A texel's nibble from the port's swizzle, the same layout the renderer uploads.
    const std::uint64_t nibble =
        openrac::renderer::swizzle::nibble_address(texture.psm, x, y, texture.bp, texture.bw);
    const std::uint8_t* const at = texture.memory + nibble / 2;

    // The chip's word is little-endian: assembled byte by byte, whatever the host's order.
    return static_cast<std::uint32_t>(at[0]) | static_cast<std::uint32_t>(at[1]) << 8
        | static_cast<std::uint32_t>(at[2]) << 16 | static_cast<std::uint32_t>(at[3]) << 24;
}

std::vector<std::vector<std::uint32_t>> decode(const ChipTexture& texture) {
    std::vector<std::vector<std::uint32_t>> rows;

    // Nothing to decode: no rows.
    if (!texture.valid()) {
        return rows;
    }

    rows.resize(static_cast<std::size_t>(texture.height));

    for (int y = 0; y < texture.height; ++y) {
        rows[static_cast<std::size_t>(y)].resize(static_cast<std::size_t>(texture.width));

        for (int x = 0; x < texture.width; ++x) {
            rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = texel32(texture, x, y);
        }
    }

    return rows;
}

}  // namespace openrac::soft
