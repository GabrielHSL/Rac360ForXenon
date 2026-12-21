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
#if defined(OPENRAC_DIRECT_SHADERS)
#include "renderer_shaders.h"
#endif

namespace {

using namespace openrac::gl;

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

constexpr int kWidth = 64;
constexpr int kHeight = 64;

// The quad over the whole screen: a clip-space position, then its texture coordinate.
constexpr float kQuad[6][4] = {
    {-1.0f, -1.0f, 0.0f, 0.0f},
    {1.0f, -1.0f, 1.0f, 0.0f},
    {-1.0f, 1.0f, 0.0f, 1.0f},
    {1.0f, -1.0f, 1.0f, 0.0f},
    {1.0f, 1.0f, 1.0f, 1.0f},
    {-1.0f, 1.0f, 0.0f, 1.0f},
};

// The 2 x 2 texture, a row at a time from its top: blue, white, red, green.
constexpr std::uint8_t kTexels[2 * 2 * 4] = {
    0, 0, 255, 255, 255, 255, 255, 255, 255, 0, 0, 255, 0, 255, 0, 255,
};

// The read pixels of the whole screen, the first row at the bottom (GL's order).
std::vector<std::uint8_t>& read_screen() {
    static std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * kHeight * 4);
    glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
}

// The RGBA of a picture pixel (x from the left, y from the top): the readback's rows are
// bottom-up, as GL reads them.
const std::uint8_t* pixel_at(const std::vector<std::uint8_t>& pixels, int x, int y) {
    return pixels.data() + ((static_cast<std::size_t>(kHeight - 1 - y) * kWidth) + x) * 4;
}

bool is(const std::uint8_t* pixel, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    return pixel[0] == r && pixel[1] == g && pixel[2] == b && pixel[3] == a;
}

}  // namespace

int main() {
    openrac::vk_gl::set_screen(kWidth, kHeight);
#if defined(OPENRAC_VK_GL_GLSLANG)
    openrac::vk_gl::use_glslang();
#else
    // Without a GLSL compiler nothing here can run: the console gets glslang-xenon later.
    std::printf("vk_gl: no GLSL compiler in this build\n");
    return 77;
#endif

    // A texture: the four texels, sampled without filtering.
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, kTexels);

    // The program from the registered pair, with its sampler and its tint.
    const GLchar* const vertex_source = vk_gl_test_shaders::vk_gl_quad_vert_source;
    const GLchar* const fragment_source = vk_gl_test_shaders::vk_gl_quad_frag_source;
    const GLuint vertex = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertex, 1, &vertex_source, nullptr);
    glCompileShader(vertex);
    const GLuint fragment = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragment, 1, &fragment_source, nullptr);
    glCompileShader(fragment);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    check(linked != 0, "the program links");
    glUseProgram(program);
    const GLint texture_uniform = glGetUniformLocation(program, "u_texture");
    const GLint tint_uniform = glGetUniformLocation(program, "tint");
    check(texture_uniform >= 0, "the texture uniform is found");
    check(tint_uniform >= 0, "the tint uniform is found");
    glUniform1i(texture_uniform, 0);
    glUniform4f(tint_uniform, 1.0f, 1.0f, 1.0f, 1.0f);

    // The quad's vertices, one buffer, two attributes.
    GLuint buffer = 0;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof kQuad, kQuad, GL_STATIC_DRAW);
    GLuint array = 0;
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (const void*)(2 * sizeof(float)));

    // The frame: black, then the textured quad.
    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Each quadrant of the screen is its texel, in GL's orientation (v = 0 is the texture's
    // first uploaded row, at the bottom of the screen).
    const std::vector<std::uint8_t>& pixels = read_screen();
    check(is(pixel_at(pixels, 8, 8), 255, 0, 0, 255), "the top-left quadrant is the texture's red");
    check(is(pixel_at(pixels, 56, 8), 0, 255, 0, 255), "the top-right quadrant is the texture's green");
    check(is(pixel_at(pixels, 8, 56), 0, 0, 255, 255), "the bottom-left quadrant is the texture's blue");
    check(is(pixel_at(pixels, 56, 56), 255, 255, 255, 255), "the bottom-right quadrant is the texture's white");

    // The scissor cuts the rest, and the tint multiplies.
    glUniform4f(tint_uniform, 0.5f, 0.5f, 0.5f, 1.0f);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, kWidth / 2, kHeight / 2);
    glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    const std::vector<std::uint8_t>& cut = read_screen();
    const std::uint8_t* const half = pixel_at(cut, 8, 56);
    check(half[2] >= 127 && half[2] <= 128 && half[0] == 0 && half[1] == 0, "the scissor draws its half, tinted");
    check(is(pixel_at(cut, 56, 56), 0, 0, 0, 255), "the scissor cuts the rest");

#if defined(OPENRAC_DIRECT_SHADERS)
    // The replay's real direct pair, composed as the renderer composes it (its precision aliases
    // added), links through the backend: the transform takes its plain uniforms and glslang its
    // GLSL.
    const std::string direct_vertex_text =
        openrac::renderer::shader_precision_source(openrac::renderer::shaders::direct_vert, false);
    const std::string direct_fragment_text =
        openrac::renderer::shader_precision_source(openrac::renderer::shaders::direct_frag, false);
    const GLchar* const direct_vertex = direct_vertex_text.c_str();
    const GLchar* const direct_fragment = direct_fragment_text.c_str();
    const GLuint direct_vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(direct_vs, 1, &direct_vertex, nullptr);
    glCompileShader(direct_vs);
    const GLuint direct_fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(direct_fs, 1, &direct_fragment, nullptr);
    glCompileShader(direct_fs);
    const GLuint direct_program = glCreateProgram();
    glAttachShader(direct_program, direct_vs);
    glAttachShader(direct_program, direct_fs);
    glLinkProgram(direct_program);
    GLint direct_linked = 0;
    glGetProgramiv(direct_program, GL_LINK_STATUS, &direct_linked);
    check(direct_linked != 0, "the direct shader pair links through the Vulkan backend");
    glUseProgram(direct_program);
    check(glGetUniformLocation(direct_program, "textured") >= 0, "the direct pair's uniforms are found");
    check(glGetUniformLocation(direct_program, "fog_enable") >= 0, "a second stage's uniform is found");
#endif

    openrac::vk_gl::shutdown();
    std::printf(failures == 0 ? "vk_gl: PASS\n" : "vk_gl: %d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
