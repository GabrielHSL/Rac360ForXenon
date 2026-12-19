// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The program state the software GL shares with its shader layer (soft_shader.cpp): which GLSL
// program is current, as a kind the software draw knows, and the uniforms it was given. The
// shader layer recognises the port's GLSL sources by their text and maps each uniform name to an
// id here; the draw reads them by id.

#pragma once

#include <array>
#include <cstddef>

namespace openrac::soft {

// The programs the software renderer has an implementation of. The port's direct renderer draws
// with the first two; the world adds the scene's programs as they are implemented. Anything else
// is a program the replay does not draw.
enum class ProgramKind {
    None,
    Direct,        // renderer/shaders/direct.vert + direct.frag
    DirectMasked,  // direct.frag with OPENRAC_SAMPLE_MASK (the alpha test's second pass)
    Sky,           // viewer/shaders/sky.vert + sky.frag (the world's sky shells)
    MeshSolid,     // viewer/shaders/mesh.vert + mesh.frag, OPENRAC_SOLID (static solid colour)
    MeshAlpha,     // mesh.vert + mesh.frag, static colour with cutout/alpha (ties, shrubs)
    MeshTranslucent,  // mesh.vert + mesh.frag, static colour, the translucent pass alone
    MeshMoby,      // mesh.vert + mesh.frag, specialised colour, a live moby (skinned, lit)
    Mesh,          // mesh.vert + mesh.frag, the general program (every pass)
    MeshDepthSolid,  // mesh_depth.vert + mesh_depth.frag, OPENRAC_DEPTH_SOLID: depth alone
    MeshDepth,     // mesh_depth.vert + mesh_depth.frag, with the texture's alpha discards
    Effect,        // effect.vert + the direct fragment (effects shade as the chip does)
    ShadowVolume,  // renderer/shaders/shadow.vert + shadow.frag (the stencil count)
    ShadowComposite,  // shadow_composite.vert + shadow.frag (the darkening)
};

// Where the named uniforms of a non-direct program start in glGetUniformLocation's numbering
// (the direct program's ids are below it, soft_program.h's UniformId).
inline constexpr int kNamedUniformBase = 1024;

// One uniform the direct shader declares, in the order soft_shader.cpp names them.
enum UniformId {
    kTextured,
    kTcc,
    kTfx,
    kTexAlphaScale,
    kFogEnable,
    kFogColour,
    kAlphaTest,
    kAlphaRef,
    kAlphaKeepFailing,
    kDistanceField,
    kSharpenAlpha,
    kSharpScale,
    kTexT0,
    kTexT1,
    kPixelOffset,
    kSourceScale,
    kSourceFix,
    kUniformCount
};

// A uniform's four floats (an int is stored in the first, as GL stores it).
using UniformValues = std::array<std::array<float, 4>, kUniformCount>;

// The current program's kind, ProgramKind::None when none is in use.
ProgramKind active_program_kind();

// The current program's uniforms; zero when no program is in use.
const UniformValues& active_uniforms();

// The id of the uniform named `name`, -1 for one the direct shader does not declare.
int uniform_id_for_name(const char* name);

}  // namespace openrac::soft
