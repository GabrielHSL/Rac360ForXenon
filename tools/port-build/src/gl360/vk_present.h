// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The GPU present of the 360 replay (ADR-013): the display's swapchain through Vulkan
// (vulkan4xenon), so the picture is drawn by the Xenos instead of the CPU. The first step clears
// each frame to a colour that changes, proving the swapchain path inside the game; the replay's
// picture as a texture comes next.

#pragma once

#include <cstdint>

namespace openrac::replay {

// Opens the display's Vulkan swapchain, once; false (with the reason logged) when it cannot.
bool gpu_present_start();

// Clears the next swapchain image to `colour` (0xAARRGGBB) and presents it; false when the GPU
// present is not up.
bool gpu_present_show(std::uint32_t colour);

// Waits for the queued frames and closes the swapchain and device.
void gpu_present_shutdown();

}  // namespace openrac::replay
