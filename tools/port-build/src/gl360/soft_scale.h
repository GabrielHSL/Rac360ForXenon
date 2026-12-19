// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The display's scaling for the 360 replay: a 0xAARRGGBB picture scaled, bilinearly, into the
// display's Xenos tiled front buffer, centred with black sides. It is kept apart from the replay
// so the host can test and time it (test_soft_scale.cpp).

#pragma once

#include <cstdint>

namespace openrac::replay {

// Where a picture of `aspect` (width / height) lands in a `width` x `height` display: centred
// and as large as fits, the rest black.
struct Shown {
    int width = 0;
    int height = 0;
    int left = 0;
    int top = 0;
};

Shown shown_rect(int width, int height, float aspect);

// The word offset of texel (x, y) in a 32-bit Xenos tiled surface `pitch_texels` wide.
std::uint32_t tiled_offset(std::uint32_t x, std::uint32_t y, std::uint32_t pitch_texels);

// Scales `source`, a `source_width` x `source_height` picture of 0xAARRGGBB, into the
// `width` x `height` display at `pitch` words, as a picture of `aspect`, filtered bilinearly
// (the 1:1 pixels aside, a nearest scale of a non-integer factor makes an uneven grid); outside
// the picture the display is black. The taps and the tiled offsets depend only on the sizes, so
// they are made once and kept for the frames after.
void scale_into(
    const std::uint32_t* source,
    int source_width,
    int source_height,
    std::uint32_t* pixels,
    int width,
    int height,
    int pitch,
    float aspect
);

}  // namespace openrac::replay
