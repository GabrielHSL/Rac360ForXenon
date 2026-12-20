// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The Vulkan GL backend's test (vk_gl.cpp): a registered shader pair, a vertex array, a texture and
// the default framebuffer, drawn on the host's Vulkan driver and checked a pixel at a time. Skips
// (exit 77) when the host has no Vulkan device.
//
//   g++ -std=c++20 -O2 -I port -I port/runtime/include -I port/game/common/include -I sdk/include \
//     -I tools/port-build/src/shaders \
//     tools/port-build/src/gl360/vk_gl.cpp port/common/log.cpp tools/port-build/src/gl360/test_vk_gl.cpp \
//     -lvulkan -o /tmp/test_vk_gl && /tmp/test_vk_gl

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "renderer/gl/gl.h"
#include "renderer/gl/shader_precision.h"
#include "vk_gl.h"
#include "vk_gl_glslang.h"
#include "vk_gl_test_shaders.h"


    openrac::vk_gl::shutdown();
    std::printf(failures == 0 ? "vk_gl: PASS\n" : "vk_gl: %d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
