// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// SPIR-V of the GLSL beside this header, compiled by glslang (-V, Vulkan 1.0) with
// tools/build_shader_header.py: do not edit, change the GLSL and regenerate.
#pragma once

#include <cstdint>

namespace vk_gl_test_shaders {

// vk_gl_quad.vert
inline constexpr char vk_gl_quad_vert_source[] = R"glsl(#version 410 core
// The vk_gl test's vertex stage: a clip-space quad, its texture coordinates 0..1.
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_uv;
layout(location = 0) out vec2 v_uv;

void main()
{
    gl_Position = vec4(a_position, 0.0, 1.0);
    v_uv = a_uv;
}
)glsl";

// vk_gl_quad.frag
inline constexpr char vk_gl_quad_frag_source[] = R"glsl(#version 410 core
// The vk_gl test's fragment stage: the bound texture, tinted. The uniforms are GL's plain ones:
// vk_gl moves the sampler to a descriptor binding and the tint into its push constants.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
uniform sampler2D u_texture;
uniform vec4 tint;

void main()
{
    o_color = texture(u_texture, v_uv) * tint;
}
)glsl";

}  // namespace vk_gl_test_shaders
