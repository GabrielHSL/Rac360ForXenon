// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The Shader class of the 360 replay (shader.h): the port's renderer/gl/shader.cpp replaced by
// the software GL's program objects (soft_gl.cpp). A program is recognised by its GLSL text:
// the direct pair the replay draws with links, anything else fails to build with a message, so a
// renderer the replay does not implement is never drawn with the wrong program.

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "renderer/gl/gl.h"
#include "renderer/gl/shader.h"
#include "soft_program.h"

namespace openrac::renderer {

namespace {
// The program names, for the debug log of which programs a frame draws with.
std::map<unsigned, std::string>& program_names() {
    static std::map<unsigned, std::string> names;
    return names;
}
}  // namespace

// The Shader class (shader.h) over the software program table.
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
    const std::string vertex_text(vertex);
    const std::string fragment_text(fragment);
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

    // The program's kind is what the replay draws with: only the direct programs have one.
    glUseProgram(program);
    const bool known = openrac::soft::active_program_kind() != openrac::soft::ProgramKind::None;
    glUseProgram(0);

    if (std::getenv("OPENRAC_SOFT_GL_DEBUG") != nullptr) {
        std::fprintf(stderr, "shader build: %.*s -> %s\n", static_cast<int>(name.size()),
                     name.data(), known ? "known" : "none");
    }

    // A shader the replay does not implement is a failed build, reported, never drawn. The M11
    // harness (OPENRAC_SOFT_GL_LAZY) keeps going so the shaders that are implemented still draw;
    // the program is dropped and its draws do nothing.
    if (!known) {
        error = std::string(name) + ": the software renderer has no program for this shader";
        glDeleteProgram(program);
        if (std::getenv("OPENRAC_SOFT_GL_LAZY") != nullptr) {
            std::fprintf(stderr, "shader: %s (skipped)\n", error.c_str());
            m_program = 0;
            return true;
        }
        return false;
    }

    m_program = program;
    if (std::getenv("OPENRAC_SOFT_GL_DEBUG") != nullptr) {
        program_names()[program] = std::string(name);
    }
    return true;
}

bool Shader::build_compute(std::string_view name, std::string_view, std::string& error) {
    error = std::string(name) + ": compute shaders have no software program on the 360";
    return false;
}

void Shader::use() const {
    openrac::gl::glUseProgram(m_program);
    if (std::getenv("OPENRAC_SOFT_GL_DEBUG") != nullptr) {
        static std::map<unsigned, int> counts;
        if (m_program != 0 && counts[m_program]++ == 0) {
            const auto& names = program_names();
            const auto it = names.find(m_program);
            std::fprintf(stderr, "shader used: %s\n",
                         it != names.end() ? it->second.c_str() : "?");
        }
    }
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
