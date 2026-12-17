// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The 360 replay's feed (docs/10-arquitetura/RENDERER-360.md): the game's VIF1 display list
// walked out of guest memory, its DIRECT data run through the port's direct renderer over the
// software GL, and the frame shown on the console's display. The port's program calls it where
// the window's frontend would (program/game_host.cpp, program/vsync.cpp), under
// OPENRAC_XSDK_RENDER.

#pragma once

#include <cstdint>

namespace openrac::replay {

// A display list sent to VIF1: its first DMA tag in game memory. Reads it, keeps the DIRECT data
// and hands it to the direct renderer.
void submit(std::uint32_t chain);

// Ends the frame: draws what was submitted into the replay's frame and scales it into the
// display's front buffer (0xAARRGGBB, first row on top).
void present(std::uint32_t* pixels, int width, int height, int pitch);

// Frees what the replay made; the next submit makes it again.
void shutdown();

}  // namespace openrac::replay
