// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 360 replay's feed (docs/10-arquitetura/RENDERER-360.md): the game's VIF1 display list
// walked out of guest memory, its DIRECT data run through the port's direct renderer over the
// software GL, and the frame shown on the console's display. The port's program calls it where
// the window's frontend would (program/game_host.cpp, program/vsync.cpp), under
// OPENRAC_SOFT_REPLAY.

#pragma once

#include <cstdint>

#include "openrac/ui_item.h"

namespace openrac::replay {

// Draws a movie's RGBA picture into the display's front buffer (Xenos tiled), scaled as the
// replay scales its own frame; used by the console movie player (program/vsync.cpp).
void show_movie(
    const std::uint8_t* rgba,
    int width,
    int height,
    std::uint32_t* pixels,
    int display_width,
    int display_height,
    int pitch
);

// The game's display changed: where its draw buffer starts (a GS block) and how many lines it
// has, as the frontend tells the renderer (program/game_host.cpp).
void set_draw_buffer(std::uint32_t block, int lines);

// The picture's shape (width / height) the game asked for: the replay shows it as a television
// would, filling the display up to that shape (a 16:9 picture fills a 16:9 display).
void set_picture_aspect(float aspect);

// The picture's shape now: 16:9 (the console's television) unless a build or a run set another.
float picture_aspect();

// A picture the game's code asked the 2D layer to draw (openrac_frame_picture_image): decoded from
// game memory and put in the replay's frame, as the window's frontend draws it. `rect` is in the
// game's 2D pixels, null for the picture's own area.
void picture_image(
    const openrac_game_ui_image* image, const float* rect, std::uint32_t rgba, int blend
);

// The PC harness's scripted pad (OPENRAC_SOFT_PAD, "first-last:button,...", the tick numbers):
// fills the DualShock state the game reads when it is set and the tick is in a run. False when
// there is no script (the game reads its real pad).
bool scripted_pad(std::uint64_t frame, std::uint16_t* buttons, std::uint8_t analog[4]);

// A display list sent to VIF1: its first DMA tag in game memory. Reads it, keeps the DIRECT data
// and hands it to the direct renderer.
void submit(std::uint32_t chain);

// Ends the frame: draws what was submitted into the replay's frame.
void draw_frame();

// Writes the replay's frame as a binary PPM picture (the PC harness).
bool write_frame(const char* path);

// Writes the display's 0xAARRGGBB picture (Xenos tiled) as a binary PPM (the PC harness).
bool write_display(const char* path, const std::uint32_t* pixels, int width, int height, int pitch);

// Draws the frame and scales it into the display's front buffer (0xAARRGGBB, first row on top,
// Xenos tiled).
void present(std::uint32_t* pixels, int width, int height, int pitch);

// The frame presented through the GPU present (ADR-013, vk_present.h) instead of the display's
// front buffer: the picture is a texture the Xenos draws on the swapchain. True when the GPU
// present owns the display (the caller then leaves the platform's display alone); false when it
// is not up, and the software path runs.
bool present_gpu();

// A movie's RGBA picture through the GPU present, as present_gpu shows the replay's frame. True
// when it drew (or when the GPU present owns the display but the picture was empty); false when
// the GPU present is not up.
bool show_movie_gpu(const std::uint8_t* rgba, int width, int height);

// Frees what the replay made; the next submit makes it again.
void shutdown();

}  // namespace openrac::replay
