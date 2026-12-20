// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The Shader class of the replay on vk_gl (shader.h): the port's renderer/gl/shader.cpp over the
// Vulkan backend's program objects, which vk_gl compiles from the GLSL it is given. No program
// is recognised by name here: a shader that does not compile fails its build with vk_gl's log.

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "renderer/gl/gl.h"
#include "renderer/gl/shader.h"
#include "renderer/gl/shader_precision.h"

namespace openrac::renderer {
namespace {

// The renderer's marker swap (shader_sources.h), kept here so the replay needs no renderer
// library: the plain sampler stands in for the enhanced one (the 360 has no enhanced rendering).
std::string fragment_source(std::string source) {
    constexpr std::string_view marker = "// OPENRAC_UPSCALED_TEXTURE_COLOURS_SOURCE";
    if (const auto at = source.find(marker); at != std::string::npos) {
        source.replace(
            at, marker.size(),
            "vec4 sample_upscaled_texture_colours(vec2 uv) { return texture(tex_T0, uv); }\n"
        );
    }
    return source;
}

}  // namespace

Shader::~Shader() = default;

Shader::Shader(Shader&& other) noexcept
    : m_program(other.m_program), m_locations(std::move(other.m_locations)) {
    other.m_program = 0;
}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        m_program = other.m_program;
        m_locations = std::move(other.m_locations);
        other.m_program = 0;
    }

    return *this;
}

bool Shader::build(
    std::string_view name, std::string_view vertex, std::string_view fragment, std::string& error
) {
    using namespace openrac::gl;

    release();

    const GLuint vertex_shader = glCreateShader(GL_VERTEX_SHADER);
    const GLuint fragment_shader = glCreateShader(GL_FRAGMENT_SHADER);
    // The renderer's shaders use the precision aliases (mp_*): the Xenos has no FP16 arithmetic,
    // so they are the float ones. The fragment's helper marker is swapped as the port does
    // (shader_sources.h), and an enhanced build gets its define.
    const std::string vertex_text = shader_precision_source(vertex, false);
    const std::string fragment_text = shader_precision_source(fragment_source(std::string(fragment)), false);
    const char* const vertex_source = vertex_text.c_str();
    const char* const fragment_source = fragment_text.c_str();
    glShaderSource(vertex_shader, 1, &vertex_source, nullptr);
    glShaderSource(fragment_shader, 1, &fragment_source, nullptr);
    glCompileShader(vertex_shader);
    glCompileShader(fragment_shader);

    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex_shader);
    glAttachShader(program, fragment_shader);
    glLinkProgram(program);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);

    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == 0) {
        error = std::string(name) + ": the program did not link on the Vulkan backend";
        glDeleteProgram(program);
        return false;
    }

    m_program = program;
    if (std::getenv("OPENRAC_VK_GL_DEBUG") != nullptr) {
        std::fprintf(stderr, "shader built: %.*s\n", static_cast<int>(name.size()), name.data());
    }
    return true;
}

bool Shader::build_compute(std::string_view name, std::string_view, std::string& error) {
    error = std::string(name) + ": compute shaders are not in the replay's Vulkan backend yet";
    return false;
}

void Shader::use() const {
    openrac::gl::glUseProgram(m_program);
}

int Shader::uniform(const char* name) const {
    // The locations are cached, as the GL program's would be.
    for (const auto& [key, location] : m_locations) {
        if (key == name) {
            return location.location;
        }
    }

    const int location = openrac::gl::glGetUniformLocation(m_program, name);
    m_locations.emplace(name, Location{std::string(name), location});
    return location;
}

void Shader::release() {
    openrac::gl::glDeleteProgram(m_program);
    m_program = 0;
    m_locations.clear();
}

}  // namespace openrac::renderer
