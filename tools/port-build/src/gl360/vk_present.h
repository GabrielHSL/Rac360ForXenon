// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The GPU present of the 360 replay (ADR-013): the display's swapchain through Vulkan
// (vulkan4xenon) on the device the Vulkan raster made (vk_gl.h) - one process has one GPU owner
// (xsdk_gpu_open asserts it) - so the replay's picture is sampled straight from the raster's
// image, or uploaded from the CPU for a movie. The swapchain is made of xsdk_present's front
// buffers, so while this is up the replay owns the display and the platform's Display is not
// opened.

#pragma once

#include <cstdint>

namespace openrac::replay {

// Opens the display's swapchain and what draws a picture on it, on the Vulkan vulkan() gave,
// once; false (with the reason logged) when it cannot. The handles are the values vk_gl's
// Vulkan struct gives.
bool gpu_present_start(
    unsigned long long instance,
    unsigned long long physical,
    unsigned long long device,
    unsigned long long queue,
    unsigned queue_family
);

// Draws `pixels` (0xAARRGGBB, `width` x `height`, first row on top) over the display, kept to
// `aspect` (width / height) and centred with black sides, and presents it; false when the GPU
// present is not up or no display image was free.
bool gpu_present_picture(const std::uint32_t* pixels, int width, int height, float aspect);

// Draws an image already on the device (the raster's picture: `image` and `view`, read in
// `layout`, one of the VkImageLayout values) over the display, as gpu_present_picture does.
bool gpu_present_image(
    unsigned long long image,
    unsigned long long view,
    int layout,
    int width,
    int height,
    float aspect
);

// Waits for the queued frames and closes the swapchain (the device stays its owner's).
void gpu_present_shutdown();

}  // namespace openrac::replay
