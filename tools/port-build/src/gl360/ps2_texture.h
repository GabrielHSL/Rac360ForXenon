// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The chip's texture memory for the software replay (docs/10-arquitetura/RENDERER-360.md): a
// texel's place comes from the port's own swizzle (renderer/textures/texture.cpp), so the replay
// and the renderer agree on the layout instead of two implementations drifting apart.

#pragma once

#include <cstdint>
#include <vector>

namespace openrac::soft {

// A texture as the chip holds it: 8 KB pages of blocks from `bp`, `bw` 64-pixel units wide.
struct ChipTexture {
    const std::uint8_t* memory = nullptr;  // The start of the base block.
    std::uint8_t psm = 0;                  // gs.h's kPsmct32, kPsmt8, ...
    std::uint32_t bp = 0;                  // The block address.
    std::uint32_t bw = 0;                  // The buffer width, in 64-pixel units.
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const {
        return memory != nullptr && width > 0 && height > 0;
    }
};

// The pixel at x, y of a PSMCT32 texture, as 0xAARRGGBB (the chip's word is RGBA, little-endian).
std::uint32_t texel32(const ChipTexture& texture, int x, int y);

// The whole texture in raster order, 0xAARRGGBB, one vector a row: what the software
// rasterizer's DrawState samples (it takes linear pixels, so the chip's layout is decoded once a
// texture, not once a pixel).
std::vector<std::vector<std::uint32_t>> decode(const ChipTexture& texture);

}  // namespace openrac::soft
