// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The host's GLSL compiler for vk_gl (ADR-013): glslang, the compiler the port's Vulkan renderer
// already builds. The console has no glslang: there the same hook is filled by glslang-xenon,
// which compiles GLSL to SPIR-V on the 360.

#pragma once

namespace openrac::vk_gl {

// Registers glslang as the GLSL compiler of the program objects.
void use_glslang();

}  // namespace openrac::vk_gl
