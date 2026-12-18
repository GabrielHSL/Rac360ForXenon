// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software GL's frame (soft_gl.cpp): the pixels the replay draws into, set by the 360
// presenter from the display's front buffer, and read back to show it.

#pragma once

#include <cstdint>

namespace openrac::soft {

// The default framebuffer (GL name 0): 32-bit pixels, 0xAARRGGBB, first row on top, and the depth
// of each pixel.
struct Screen {
    std::uint32_t* pixels = nullptr;
    float* depth = nullptr;
    int width = 0;
    int height = 0;
    int pitch_pixels = 0;

    [[nodiscard]] bool valid() const {
        return pixels != nullptr && depth != nullptr && width > 0 && height > 0
               && pitch_pixels >= width;
    }
};

// Points the default framebuffer at `screen` (kept until changed).
void set_screen(const Screen& screen);

// The default framebuffer now.
Screen screen();

// The time spent rasterising draws since the last reset, in seconds: what glDrawArrays and
// glDrawElements cost, as against the rest of a frame's GL work.
double raster_seconds();

// Starts the raster timer again.
void reset_raster_timer();

// The fragments (pixels inside a triangle, before the depth test) rasterised since the last
// reset: with raster_seconds() it says whether a frame costs by pixel or by triangle. Counted
// by soft_raster.cpp's loops.
double raster_fragments();

// The fragment count itself, added to by the rasterizer, and how many of them the constant
// fill's fast path (and the vector kernels) drew: the rest goes through the general path.
extern double g_raster_fragments;
extern double g_raster_fragments_fast;

// Why a textured draw stayed on the general path, one count of fragments each (soft_raster.cpp's
// kernel_reason): the blending, alpha test, source scale, filtering, wrapping, texture function
// and perspective/divisor conditions of the vector kernel, plus one for the draws it does not
// consider. Logged by the replay, so a console run says which condition keeps it busy.
inline constexpr int kRasterReasonCount = 14;
extern double g_raster_reason_fragments[kRasterReasonCount];

// The first non-standard blend of the frame (src, dst, equation; the last entry set once):
// what the vector kernel would have to implement to draw those fragments.
extern unsigned g_raster_blend_seen[4];

}  // namespace openrac::soft
