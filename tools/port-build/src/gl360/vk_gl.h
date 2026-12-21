// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The Vulkan backend of openrac::gl for the 360 replay (ADR-013, P33): the GL the port's direct
// renderer calls, carried out with Vulkan commands instead of the software rasterizer, so the
// Xenos draws. On the 360 it runs over vulkan4xenon; on the PC, over the host's Vulkan driver
// (Mesa's lavapipe in the tests), where it is developed and compared with soft_gl.
//
// Only what the replay needs is implemented, and anything not yet implemented is a no-op with a
// warning (never silently wrong pixels). The shader layer takes the GLSL text the renderer
// composes and compiles it with the compiler the build provides: glslang on the host
// (vk_gl_glslang.cpp), glslang-xenon on the console later. Without one, SPIR-V registered by
// register_shaders is used.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace openrac::vk_gl {

// The surface glReadPixels, glScissor and the default framebuffer use, in pixels. Set before the
// first GL call; the default is 512 x 448, the replay's picture.
void set_screen(int width, int height);

// Compiles a linked program's two stages of Vulkan GLSL to SPIR-V, mapping the varyings across
// them. False with a message in `log` when a stage does not compile.
using GlslCompiler = bool (*)(
    const char* vertex_source,
    const char* fragment_source,
    std::vector<std::uint32_t>* vertex_spirv,
    std::vector<std::uint32_t>* fragment_spirv,
    std::string* log
);

// The compiler the program objects use, from the next link on; null keeps the registered SPIR-V.
void set_glsl_compiler(GlslCompiler compiler);

// A uniform of a registered program: the GL name the renderer asks for, and where the shader
// reads it - a sampler at `binding` when `sampler` is true, else a value at `offset` bytes in the
// program's push constants.
struct Uniform {
    const char* name;
    bool sampler;
    std::uint32_t binding;
    std::uint32_t offset;
};

// Registers the SPIR-V of a GLSL vertex/fragment pair, keyed by the GLSL text itself (what
// glShaderSource receives), used when no compiler is set. The uniforms name what the renderer
// sets through glGetUniformLocation/glUniform*.
void register_shaders(
    const char* vertex_glsl,
    const std::uint32_t* vertex_spirv,
    std::uint32_t vertex_bytes,
    const char* fragment_glsl,
    const std::uint32_t* fragment_spirv,
    std::uint32_t fragment_bytes,
    const Uniform* uniforms,
    std::uint32_t uniform_count
);

// The Vulkan the raster made, for a presenter sharing it (vk_present.h): the handles as values,
// so this header stays free of Vulkan's.
struct Vulkan {
    unsigned long long instance = 0;
    unsigned long long physical = 0;
    unsigned long long device = 0;
    unsigned long long queue = 0;
    unsigned queue_family = 0;
};

// Makes the context if it is not made and gives its Vulkan handles; false when it cannot.
bool vulkan(Vulkan* out);

// The GPU bytes the backend holds: its textures, its buffers, and the host-visible ones kept
// between calls. Logged by the replay's report, to see where the console's heap goes.
struct HeldBytes {
    unsigned long long textures = 0;
    unsigned long long buffers = 0;
    unsigned long long host = 0;
};
bool held_bytes(HeldBytes* out);

// The picture drawn last, as a sampler reads it: its image and view, the layout it is in
// (a VkImageLayout), and its size.
bool screen_picture(
    unsigned long long* image,
    unsigned long long* view,
    int* layout,
    int* width,
    int* height
);

// Moves the picture's image to the layout a sampler needs (true), or back to its attachment
// layout after (false); submits and waits. False when there is no picture.
bool screen_sample(bool for_sampling);

// Destroys the Vulkan context and every object; the next GL call makes a context again.
void shutdown();

}  // namespace openrac::vk_gl
