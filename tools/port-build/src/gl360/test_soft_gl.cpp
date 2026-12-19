// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software GL's test (soft_gl.cpp, soft_shader.cpp): a program of the direct shader's shape,
// a vertex array, a texture and a framebuffer, drawn on the host and checked a pixel at a time.
//
//   g++ -std=c++20 -O2 -I port -I port/runtime/include -I port/game/common/include -I sdk/include \
//     tools/port-build/src/gl360/soft_gl.cpp tools/port-build/src/gl360/soft_shader.cpp \
//     tools/port-build/src/gl360/soft_raster.cpp tools/port-build/src/gl360/test_soft_gl.cpp \
//     -o /tmp/test_soft_gl && /tmp/test_soft_gl

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "renderer/gl/gl.h"
#include "soft_gl.h"

namespace {

using namespace openrac::gl;

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

// The direct vertex shader's shape, as the shader layer recognises it.
constexpr const char* kVertex = R"(#version 410 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 stq;
layout(location = 2) in vec4 colour;
layout(location = 3) in float fog;
uniform vec2 pixel_offset;
out vec3 v_stq;
void main() {
    gl_Position = vec4(position.xy + pixel_offset, position.z, 1.0);
    v_stq = stq;
})";

// The direct fragment shader's shape.
constexpr const char* kFragment = R"(#version 410 core
in vec3 v_stq;
uniform int textured;
uniform int alpha_keep_failing;
void main() {
    out_colour = vec4(v_stq, 1.0);
})";

// The sky's shader shape (viewer/shaders/sky.vert/.frag), as the shader layer recognises it.
constexpr const char* kSkyVertex = R"(#version 410 core
layout(location = 0) in vec3 position;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 colour;
uniform mat4 view_projection;
uniform mat4 shell;
out vec2 v_uv;
out vec4 v_colour;
void main() {
    gl_Position = view_projection * shell * vec4(position, 1.0);
    v_uv = uv;
    v_colour = colour;
})";

constexpr const char* kSkyFragment = R"(#version 410 core
in vec2 v_uv;
in vec4 v_colour;
uniform sampler2D tex_T0;
uniform vec3 sky_tint;
void main() {
    vec4 texel = texture(tex_T0, v_uv);
    out_colour = vec4(vec3(texel.rgb * v_colour.rgb) * sky_tint, texel.a * v_colour.a);
})";

// The scene mesh's static colour shape (viewer/shaders/mesh.vert/.frag), as the shader layer
// recognises it: the fog pair and the probe selector out of the vertex, the solid define in the
// fragment.
constexpr const char* kMeshVertex = R"(#version 410 core
#define OPENRAC_STATIC_COLOUR 1
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 colour;
layout(location = 4) in mat4 model;
layout(location = 8) in vec4 tint;
uniform mat4 view_projection;
uniform vec4 fog_params;
out vec2 v_fog_w;
flat out vec4 v_probe_selector;
out vec2 v_uv;
out vec4 v_colour;
out vec3 v_normal;
void main() {
    vec4 world = model * vec4(position, 1.0);
    gl_Position = view_projection * world;
    v_fog_w = vec2(0.0, 1.0);
    v_probe_selector = vec4(0.0);
    v_uv = uv;
    v_colour = colour * tint;
    v_normal = mat3(model) * normal;
})";

constexpr const char* kMeshFragment = R"(#version 410 core
#define OPENRAC_COLOUR_SPECIALISED 1
#define OPENRAC_SOLID 1
in vec2 v_uv;
in vec4 v_colour;
in vec3 v_normal;
in vec2 v_fog_w;
flat in vec4 v_probe_selector;
uniform sampler2D tex_T0;
uniform vec4 material_colour;
uniform vec4 fog_colour;
uniform int cutout;
uniform int lighting;
void main() {
    vec4 texel = texture(tex_T0, v_uv);
    out_colour = vec4(texel.rgb * v_colour.rgb * material_colour.rgb, 1.0);
})";

// The depth prepass's shapes (mesh_depth.vert/.frag), as the shader layer recognises them: the
// vertex declares moby_light, the fragment's v_glow and its defines say which variant.
constexpr const char* kDepthVertex = R"(#version 410 core
layout(location = 0) in vec3 position;
layout(location = 4) in mat4 model;
layout(location = 14) in vec4 moby_light;
uniform mat4 view_projection;
void main() {
    gl_Position = view_projection * model * vec4(position, 1.0);
})";

constexpr const char* kDepthFragment = R"(#version 410 core
#ifndef OPENRAC_DEPTH_SOLID
in vec2 v_uv;
in float v_alpha;
flat in int v_glow;
uniform sampler2D tex_T0;
uniform vec4 material_colour;
uniform int cutout;
uniform int glow_pass;
uniform int effect_pass;
uniform int opacity_split;
#endif
void main() {
})";

constexpr const char* kDepthSolidFragment = R"(#version 410 core
#define OPENRAC_DEPTH_SOLID 1
void main() {
})";

// A 2 x 2 texture in GL's RGBA byte order: red, green / blue, white.
constexpr std::uint32_t kTexture[4] = {0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u, 0xFFFFFFFFu};

// The shadow volume's shader shape (renderer/shaders/shadow.vert), as the shader layer
// recognises it: the far cap kept at the far plane.
constexpr const char* kShadowVertex = R"(#version 410 core
layout(location=0) in vec3 position;
uniform mat4 view_projection;
void main() {
    gl_Position = view_projection * vec4(position,1.0);
    gl_Position.z = max(gl_Position.z,-gl_Position.w);
})";

// The shadow composite's shape (shadow_composite.vert): the full-screen triangle from the
// vertex id alone.
constexpr const char* kCompositeVertex = R"(#version 410 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2,gl_VertexID & 2);
    gl_Position = vec4(p*2.0-1.0,0.0,1.0);
})";

// The shadow fragment (shadow.frag), shared by both programs.
constexpr const char* kShadowFragment = R"(#version 410 core
uniform float opacity;
out vec4 frag_colour;
void main() { frag_colour = vec4(0.0,0.0,0.0,opacity); })";

// A program of a vertex and a fragment source, in use when it returns.
GLuint make_pair_program(const char* vertex_source, const char* fragment_source) {
    const GLuint vertex = glCreateShader(GL_VERTEX_SHADER);
    const GLuint fragment = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vertex, 1, &vertex_source, nullptr);
    glShaderSource(fragment, 1, &fragment_source, nullptr);
    glCompileShader(vertex);
    glCompileShader(fragment);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glUseProgram(program);
    return program;
}

// Makes the direct-shaped program, returns it.
GLuint make_program() {
    const GLuint vertex = glCreateShader(GL_VERTEX_SHADER);
    const GLuint fragment = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vertex, 1, &kVertex, nullptr);
    glShaderSource(fragment, 1, &kFragment, nullptr);
    glCompileShader(vertex);
    glCompileShader(fragment);
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glUseProgram(program);
    return program;
}

// Makes a texture of the 2 x 2 picture above.
GLuint make_texture() {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, kTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

}  // namespace

int main() {
    // A 32 x 32 frame with depth.
    constexpr int kWidth = 32;
    constexpr int kHeight = 32;
    std::vector<std::uint32_t> pixels(kWidth * kHeight);
    std::vector<float> depth(kWidth * kHeight);

    openrac::soft::set_screen({pixels.data(), depth.data(), kWidth, kHeight, kWidth});

    // The program, its uniforms and a vertex array of one triangle.
    const GLuint program = make_program();
    const GLint offset = glGetUniformLocation(program, "pixel_offset");
    const GLint textured = glGetUniformLocation(program, "textured");
    check(offset >= 0, "the pixel offset uniform is found");
    check(textured >= 0, "the textured uniform is found");
    glUniform2f(offset, 0.0f, 0.0f);
    glUniform1i(textured, 1);

    const GLuint texture = make_texture();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);

    struct Vertex {
        float x, y, z;
        float s, t, q;
        std::uint8_t rgba[4];
        float fog;
    };
    // A triangle covering the whole frame, each corner with a texture coordinate.
    const Vertex vertices[3] = {
        {-1.0f, -1.0f, 0.5f, 0.0f, 0.0f, 1.0f, {0x80, 0x80, 0x80, 0x80}, 1.0f},
        {3.0f, -1.0f, 0.5f, 2.0f, 0.0f, 1.0f, {0x80, 0x80, 0x80, 0x80}, 1.0f},
        {-1.0f, 3.0f, 0.5f, 0.0f, 2.0f, 1.0f, {0x80, 0x80, 0x80, 0x80}, 1.0f},
    };

    GLuint vao = 0;
    GLuint vbo = 0;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);
    constexpr auto stride = static_cast<GLsizei>(sizeof(Vertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(12));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(
        2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<const void*>(24)
    );
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(28));

    // The clear, then the triangle.
    glDisable(GL_SCISSOR_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(0.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // The texture's four quadrants, modulated by the vertex colour 0x80 (1.0). GL's t=0 is the
    // texture's first row, which the image shows at its bottom: the top half is the second row.
    check(pixels[8 * kWidth + 8] == 0xFF0000FFu, "the top-left quadrant is the texture's blue");
    check(pixels[8 * kWidth + 24] == 0xFFFFFFFFu, "the top-right quadrant is the texture's white");
    check(pixels[24 * kWidth + 8] == 0xFFFF0000u, "the bottom-left quadrant is the texture's red");
    check(pixels[24 * kWidth + 24] == 0xFF00FF00u, "the bottom-right quadrant is the texture's green");
    check(depth[8 * kWidth + 8] > 0.0f, "the triangle wrote its depth");

    // A second triangle behind the first fails the GEQUAL test.
    glDepthFunc(GL_GEQUAL);
    const Vertex behind[3] = {
        {-1.0f, -1.0f, 0.4f, 0.0f, 0.0f, 1.0f, {0xFF, 0x00, 0x00, 0x80}, 1.0f},
        {3.0f, -1.0f, 0.4f, 2.0f, 0.0f, 1.0f, {0xFF, 0x00, 0x00, 0x80}, 1.0f},
        {-1.0f, 3.0f, 0.4f, 0.0f, 2.0f, 1.0f, {0xFF, 0x00, 0x00, 0x80}, 1.0f},
    };
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(behind), behind);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    check(pixels[8 * kWidth + 8] == 0xFF0000FFu, "the nearer triangle keeps its pixel");

    // A nearer triangle with alpha blending half red over it, untextured so the red is pure.
    glUniform1i(textured, 0);
    glDepthFunc(GL_GEQUAL);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
    glBlendEquation(GL_FUNC_ADD);
    const Vertex front[3] = {
        {-1.0f, -1.0f, 0.6f, 0.0f, 0.0f, 1.0f, {0xFF, 0x00, 0x00, 0x40}, 1.0f},
        {3.0f, -1.0f, 0.6f, 2.0f, 0.0f, 1.0f, {0xFF, 0x00, 0x00, 0x40}, 1.0f},
        {-1.0f, 3.0f, 0.6f, 0.0f, 2.0f, 1.0f, {0xFF, 0x00, 0x00, 0x40}, 1.0f},
    };
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(front), front);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    const std::uint32_t blended = pixels[8 * kWidth + 8];
    check(
        ((blended >> 16) & 0xFF) > 0x60 && ((blended >> 8) & 0xFF) < 0x20
            && (blended & 0xFF) > 0x60,
        "the blend mixes the red over the texel"
    );
    glDisable(GL_BLEND);
    glUniform1i(textured, 1);

    // The scissor: GL's box (0, 0, 16, 16) is the image's bottom-left, so only those rows draw.
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(0.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 16, 16);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SCISSOR_TEST);
    check(pixels[24 * kWidth + 8] == 0xFFFF0000u, "the scissor draws its rows");
    check(pixels[8 * kWidth + 8] == 0xFF000000u, "the scissor cuts the rest");

    // The colour mask: green is not written where it is off.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glColorMask(GL_TRUE, GL_FALSE, GL_TRUE, GL_TRUE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    check(pixels[8 * kWidth + 24] == 0xFFFF00FFu, "the colour mask keeps green out");

    // An off-screen target: cleared, drawn, then copied into a texture and sampled back.
    GLuint framebuffer = 0;
    GLuint colour = 0;
    GLuint depth_buffer = 0;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glGenTextures(1, &colour);
    glBindTexture(GL_TEXTURE_2D, colour);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kWidth, kHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colour, 0);
    glGenRenderbuffers(1, &depth_buffer);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_buffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, kWidth, kHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_buffer);
    check(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "the target is complete");

    glViewport(0, 0, kWidth, kHeight);
    // The FBO's texture was just bound; the draw samples the 2 x 2 picture again.
    glBindTexture(GL_TEXTURE_2D, texture);
    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClearDepth(0.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDepthFunc(GL_GEQUAL);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // The target's top-left quadrant, read back (GL's rows from the bottom).
    std::vector<std::uint8_t> read(static_cast<std::size_t>(kWidth) * kHeight * 4);
    glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, read.data());
    // GL's rows are read from the bottom: row 8 of the array is image row kHeight - 1 - 8.
    const std::size_t top_left = (static_cast<std::size_t>(8) * kWidth + 8) * 4;
    check(read[top_left + 0] == 0xFF && read[top_left + 1] == 0 && read[top_left + 2] == 0,
          "the off-screen target holds the red texel");

    // The target as a texture through a copy, sampled into the screen.
    GLuint copy = 0;
    glGenTextures(1, &copy);
    glBindTexture(GL_TEXTURE_2D, copy);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kWidth, kHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, kWidth, kHeight);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(0.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, copy);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    check(pixels[8 * kWidth + 8] == 0xFF0000FFu, "the copied target samples back as the blue texel");

    // The sky program: a shell drawn with the identity matrices, tinted, its texel times the
    // vertex colour. The whole frame samples the texture's first texel (blue, alpha 255).
    {
        const GLuint sky_vertex = glCreateShader(GL_VERTEX_SHADER);
        const GLuint sky_fragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(sky_vertex, 1, &kSkyVertex, nullptr);
        glShaderSource(sky_fragment, 1, &kSkyFragment, nullptr);
        glCompileShader(sky_vertex);
        glCompileShader(sky_fragment);
        const GLuint sky = glCreateProgram();
        glAttachShader(sky, sky_vertex);
        glAttachShader(sky, sky_fragment);
        glLinkProgram(sky);
        glUseProgram(sky);

        const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const GLint view_projection = glGetUniformLocation(sky, "view_projection");
        const GLint shell = glGetUniformLocation(sky, "shell");
        const GLint tint = glGetUniformLocation(sky, "sky_tint");
        check(view_projection >= 0 && shell >= 0 && tint >= 0, "the sky's uniforms are found");
        glUniformMatrix4fv(view_projection, 1, GL_FALSE, identity);
        glUniformMatrix4fv(shell, 1, GL_FALSE, identity);
        glUniform3f(tint, 1.0f, 1.0f, 1.0f);

        struct SkyVertex {
            float x, y, z;
            float u, v;
            std::uint8_t rgba[4];
        };
        // A triangle over the frame, every corner on the same texel, colour half grey.
        const SkyVertex sky_vertices[3] = {
            {-1.0f, -1.0f, 0.0f, 0.25f, 0.25f, {128, 128, 128, 255}},
            {3.0f, -1.0f, 0.0f, 0.25f, 0.25f, {128, 128, 128, 255}},
            {-1.0f, 3.0f, 0.0f, 0.25f, 0.25f, {128, 128, 128, 255}},
        };

        GLuint sky_vao = 0;
        GLuint sky_vbo = 0;
        glGenVertexArrays(1, &sky_vao);
        glGenBuffers(1, &sky_vbo);
        glBindVertexArray(sky_vao);
        glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(sky_vertices), sky_vertices, GL_STREAM_DRAW);
        constexpr auto sky_stride = static_cast<GLsizei>(sizeof(SkyVertex));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sky_stride, reinterpret_cast<const void*>(0));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sky_stride, reinterpret_cast<const void*>(12));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(
            3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sky_stride, reinterpret_cast<const void*>(20)
        );

        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(GL_TEXTURE0);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // The texel is blue (0, 0, 255), the vertex colour 0.5: blue 128, alpha 255.
        const std::uint32_t sky_pixel = pixels[16 * kWidth + 16];
        check(((sky_pixel >> 16) & 0xFFu) == 128u,
              "the sky's red is the texel times the colour");
        check((sky_pixel & 0xFFu) == 0u, "the sky's blue is the texel's (zero)");
        check((sky_pixel >> 24) == 0xFFu, "the sky's alpha is the texel's times the colour's");
    }

    // The scene mesh's static colour program: one placed triangle, identity matrices, the
    // texture's first texel (red) times a half-grey vertex colour.
    {
        const GLuint mesh_vertex = glCreateShader(GL_VERTEX_SHADER);
        const GLuint mesh_fragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(mesh_vertex, 1, &kMeshVertex, nullptr);
        glShaderSource(mesh_fragment, 1, &kMeshFragment, nullptr);
        glCompileShader(mesh_vertex);
        glCompileShader(mesh_fragment);
        const GLuint mesh = glCreateProgram();
        glAttachShader(mesh, mesh_vertex);
        glAttachShader(mesh, mesh_fragment);
        glLinkProgram(mesh);
        glUseProgram(mesh);

        const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        glUniformMatrix4fv(glGetUniformLocation(mesh, "view_projection"), 1, GL_FALSE, identity);

        struct MeshVertex {
            float x, y, z;
            float nx, ny, nz;
            float u, v;
            std::uint8_t rgba[4];
            float model[16];
            float tint[4];
            float light_slot;
            float lights;
        };
        const auto mesh_vertex_at = [&](float x, float y) {
            MeshVertex v{};
            v.x = x;
            v.y = y;
            v.z = 0.5f;
            v.nz = 1.0f;
            v.u = 0.25f;
            v.v = 0.25f;
            v.rgba[0] = 128;
            v.rgba[1] = 128;
            v.rgba[2] = 128;
            v.rgba[3] = 255;
            for (int i = 0; i < 16; ++i) v.model[i] = identity[i];
            v.tint[0] = 1.0f;
            v.tint[1] = 1.0f;
            v.tint[2] = 1.0f;
            v.tint[3] = 1.0f;
            v.light_slot = 0.0f;
            v.lights = -1.0f;  // not a lit tie
            return v;
        };
        const MeshVertex mesh_vertices[3] = {
            mesh_vertex_at(-1.0f, -1.0f), mesh_vertex_at(3.0f, -1.0f),
            mesh_vertex_at(-1.0f, 3.0f)};

        GLuint mesh_vao = 0;
        GLuint mesh_vbo = 0;
        glGenVertexArrays(1, &mesh_vao);
        glGenBuffers(1, &mesh_vbo);
        glBindVertexArray(mesh_vao);
        glBindBuffer(GL_ARRAY_BUFFER, mesh_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(mesh_vertices), mesh_vertices, GL_STREAM_DRAW);
        constexpr auto mesh_stride = static_cast<GLsizei>(sizeof(MeshVertex));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, mesh_stride, reinterpret_cast<const void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, mesh_stride, reinterpret_cast<const void*>(12));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, mesh_stride, reinterpret_cast<const void*>(24));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(
            3, 4, GL_UNSIGNED_BYTE, GL_TRUE, mesh_stride, reinterpret_cast<const void*>(32)
        );
        for (unsigned column = 0; column < 4; ++column) {
            glEnableVertexAttribArray(4 + column);
            glVertexAttribPointer(
                4 + column, 4, GL_FLOAT, GL_FALSE, mesh_stride,
                reinterpret_cast<const void*>(36 + column * 16)
            );
        }
        glEnableVertexAttribArray(8);
        glVertexAttribPointer(8, 4, GL_FLOAT, GL_FALSE, mesh_stride, reinterpret_cast<const void*>(100));
        glEnableVertexAttribArray(12);
        glVertexAttribPointer(12, 1, GL_FLOAT, GL_FALSE, mesh_stride, reinterpret_cast<const void*>(116));
        glEnableVertexAttribArray(13);
        glVertexAttribPointer(13, 1, GL_FLOAT, GL_FALSE, mesh_stride, reinterpret_cast<const void*>(120));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // The texel is red (1, 0, 0), the vertex colour 128/255: red 128, opaque.
        const std::uint32_t mesh_pixel = pixels[16 * kWidth + 16];
        check(((mesh_pixel >> 16) & 0xFFu) == 128u,
              "the mesh's red is the texel times the vertex colour");
        check((mesh_pixel >> 24) == 0xFFu, "the mesh's solid program is opaque");

        // The depth prepass: the depth programs write depth alone (the renderer masks colour).
        const GLuint depth_solid = make_pair_program(kDepthVertex, kDepthSolidFragment);
        const GLuint depth_alpha = make_pair_program(kDepthVertex, kDepthFragment);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glViewport(0, 0, kWidth, kHeight);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_GEQUAL);
        glDepthMask(GL_TRUE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClearDepth(0.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const auto centre_depth = [&] {
            float value = -1.0f;
            glReadPixels(kWidth / 2, kHeight / 2, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &value);
            return value;
        };

        glBindVertexArray(mesh_vao);
        glUseProgram(depth_solid);
        glUniformMatrix4fv(
            glGetUniformLocation(depth_solid, "view_projection"), 1, GL_FALSE, identity
        );
        glDrawArrays(GL_TRIANGLES, 0, 3);
        check(std::abs(centre_depth() - 0.5f) < 0.01f, "the solid depth program writes its depth");

        // The alpha variant keeps only what the colour pass keeps: a material alpha below the
        // cut-out threshold discards.
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(depth_alpha);
        glUniformMatrix4fv(
            glGetUniformLocation(depth_alpha, "view_projection"), 1, GL_FALSE, identity
        );
        const GLint material = glGetUniformLocation(depth_alpha, "material_colour");
        glUniform1i(glGetUniformLocation(depth_alpha, "cutout"), 1);
        glUniform4f(material, 1.0f, 1.0f, 1.0f, 0.5f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        check(centre_depth() == 0.0f, "the alpha depth discards the cut-out");
        glUniform4f(material, 1.0f, 1.0f, 1.0f, 1.0f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        check(std::abs(centre_depth() - 0.5f) < 0.01f, "the alpha depth keeps the opaque texel");
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    // The shadow pass: the volumes counted in the stencil, then one composite over it.
    {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glViewport(0, 0, kWidth, kHeight);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_GEQUAL);
        glDepthMask(GL_TRUE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0.5f, 0.5f, 0.5f, 1.0f);
        glClearDepth(0.9);
        glClearStencil(0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        const GLuint volume = make_pair_program(kShadowVertex, kShadowFragment);
        const GLuint composite = make_pair_program(kCompositeVertex, kShadowFragment);
        const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

        GLuint shadow_vao = 0;
        GLuint shadow_vbo = 0;
        glGenVertexArrays(1, &shadow_vao);
        glGenBuffers(1, &shadow_vbo);
        glBindVertexArray(shadow_vao);
        glBindBuffer(GL_ARRAY_BUFFER, shadow_vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);

        // One quad of the volume over a half of the frame: the corners in GL's window space,
        // `reverse` the reversed winding, at depth z.
        const auto volume_quad = [&](bool left, bool reverse, float z) {
            const float x0 = left ? -1.0f : 0.0f;
            const float x1 = left ? 0.0f : 1.0f;
            float vertices[18] = {
                x0, -1.0f, z, x1, -1.0f, z, x0, 1.0f, z,
                x1, -1.0f, z, x1, 1.0f, z,  x0, 1.0f, z,
            };
            if (reverse) {
                for (int i = 0; i < 2; ++i) {
                    std::swap(vertices[i * 9 + 3], vertices[i * 9 + 6]);
                    std::swap(vertices[i * 9 + 4], vertices[i * 9 + 7]);
                    std::swap(vertices[i * 9 + 5], vertices[i * 9 + 8]);
                }
            }
            glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        };

        // The count's state, as the port sets it: the stencil on, no colour or depth written.
        glUseProgram(volume);
        glUniformMatrix4fv(glGetUniformLocation(volume, "view_projection"), 1, GL_FALSE, identity);
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0xff);
        glStencilFunc(GL_ALWAYS, 0, 0xff);
        glStencilOpSeparate(GL_BACK, GL_KEEP, GL_INCR_WRAP, GL_KEEP);
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_DECR_WRAP, GL_KEEP);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);

        // A back face behind the depth (the reversed test fails there): the back's increment
        // wraps 0 to 1. A front face in front passes: its operation keeps the stencil at 0.
        volume_quad(true, true, 0.4f);
        volume_quad(false, false, 0.95f);

        // The composite, as the port draws it: darken where the stencil is nonzero.
        glUseProgram(composite);
        glUniform1f(glGetUniformLocation(composite, "opacity"), 0.5f);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0);
        glStencilFunc(GL_NOTEQUAL, 0, 0xff);
        glStencilOpSeparate(GL_FRONT_AND_BACK, GL_KEEP, GL_KEEP, GL_KEEP);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // Read back (GL's rows from the bottom) and queried in image rows (first on top).
        std::vector<std::uint8_t> shadow_read(static_cast<std::size_t>(kWidth) * kHeight * 4);
        const auto read = [&] {
            glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, shadow_read.data());
        };
        const auto green = [&](int x, int y) {
            return shadow_read[(static_cast<std::size_t>(kHeight - 1 - y) * kWidth + x) * 4 + 1];
        };
        read();
        check(green(8, 16) < 100, "the composed shadow darkens the counted half");
        check(green(24, 16) == 128, "the passing half keeps its colour");

        // The exact count: the same volume twice with a pass operation leaves 2, which an EQUAL
        // composite matches (and nothing else does).
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0xff);
        glClearStencil(0);
        glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glUseProgram(volume);
        glDisable(GL_DEPTH_TEST);
        glStencilFunc(GL_ALWAYS, 0, 0xff);
        glStencilOpSeparate(GL_FRONT_AND_BACK, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        volume_quad(true, false, 0.5f);
        volume_quad(true, false, 0.5f);
        glUseProgram(composite);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0);
        glStencilFunc(GL_EQUAL, 2, 0xff);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        read();
        check(green(8, 16) < 100, "the count of two composites");
        check(green(24, 16) == 128, "a place without the count does not");

        // The write mask: a replace of 0xa5 with only the low nibble writable stores 0x05.
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0xff);
        glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glUseProgram(volume);
        glStencilMask(0x0f);
        glStencilFunc(GL_ALWAYS, 0xa5, 0xff);
        glStencilOpSeparate(GL_FRONT_AND_BACK, GL_KEEP, GL_KEEP, 0x1E01 /* GL_REPLACE */);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        volume_quad(true, false, 0.5f);
        glUseProgram(composite);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0);
        glStencilFunc(GL_EQUAL, 0x05, 0xff);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        read();
        check(green(8, 16) < 100, "the stencil write mask keeps the high bits");
        check(green(24, 16) == 128, "the mask's composite stays off elsewhere");
    }

    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
