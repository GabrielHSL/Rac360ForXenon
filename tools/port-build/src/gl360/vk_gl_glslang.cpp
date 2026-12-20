// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The host's GLSL compiler for vk_gl (vk_gl_glslang.h): glslang parses both stages of Vulkan
// GLSL, maps the varyings across them, and emits each stage's SPIR-V.

#include "vk_gl_glslang.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <SPIRV/GlslangToSpv.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/MachineIndependent/localintermediate.h>
#include <glslang/MachineIndependent/iomapper.h>

#include "vk_gl.h"

namespace openrac::vk_gl {
namespace {

// One stage, parsed with Vulkan's rules; locations and bindings it does not give are mapped.
bool parse(glslang::TShader& shader, const char* source, std::string* log) {
    shader.setStrings(&source, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, shader.getStage(), glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);
    shader.setAutoMapBindings(true);
    shader.setAutoMapLocations(true);
    const auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
    if (shader.parse(GetDefaultResources(), 450, ECoreProfile, false, false, messages)) {
        return true;
    }
    *log += shader.getInfoLog();
    *log += shader.getInfoDebugLog();
    return false;
}

bool compile(
    const char* vertex_source,
    const char* fragment_source,
    std::vector<std::uint32_t>* vertex_spirv,
    std::vector<std::uint32_t>* fragment_spirv,
    std::string* log
) {
    // glslang's process is made once for the program's life.
    static const bool made = [] {
        glslang::InitializeProcess();
        return true;
    }();
    (void)made;

    glslang::TShader vertex(EShLangVertex);
    glslang::TShader fragment(EShLangFragment);
    if (!parse(vertex, vertex_source, log) || !parse(fragment, fragment_source, log)) {
        return false;
    }

    glslang::TProgram program;
    program.addShader(&vertex);
    program.addShader(&fragment);
    const auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
    if (!program.link(messages)) {
        *log += program.getInfoLog();
        *log += program.getInfoDebugLog();
        return false;
    }

    // The varyings' locations, the same in both stages.
    const std::unique_ptr<glslang::TIoMapper> mapper(glslang::GetGlslIoMapper());
    glslang::TDefaultGlslIoResolver resolver(*program.getIntermediate(EShLangVertex));
    if (!program.mapIO(&resolver, mapper.get())) {
        *log += program.getInfoLog();
        *log += program.getInfoDebugLog();
        return false;
    }

    glslang::GlslangToSpv(*program.getIntermediate(EShLangVertex), *vertex_spirv);
    glslang::GlslangToSpv(*program.getIntermediate(EShLangFragment), *fragment_spirv);
    return true;
}

}  // namespace

void use_glslang() {
    set_glsl_compiler(&compile);
}

}  // namespace openrac::vk_gl
