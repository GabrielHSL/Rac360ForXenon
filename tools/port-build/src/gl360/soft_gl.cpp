// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The software backend of openrac::gl for the 360 replay (docs/10-arquitetura/RENDERER-360.md):
// the GL the port's renderer calls, implemented over the software rasterizer (soft_raster.h)
// instead of a GPU. The objects a renderer makes - textures, buffers, vertex arrays,
// framebuffers, renderbuffers, shader and program objects - are plain host memory here, and
// glDrawArrays runs the direct shader (direct.vert/direct.frag) over them.
//
// load() ignores the context's loader (there is no GL on the console) and returns true; the
// function table points at the implementations below from the start.
//
// Pixels are 0xAARRGGBB everywhere, first row on top: the display's frame, the textures and the
// renderbuffers. GL's own window coordinates (first row at the bottom) are converted where GL's
// entry points take or give them (glScissor, glReadPixels, glCopyTexSubImage2D).

#include "soft_gl.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "renderer/gl/gl.h"
#include "soft_program.h"
#include "soft_raster.h"

namespace gl_software {

using namespace openrac::gl;

// ---- objects ----

// A texture: an image in 0xAARRGGBB, or depth when it is a depth texture, or four floats a texel
// when it was uploaded as RGBA32F (the joint palette), and how it is sampled.
struct TextureObject {
    bool used = false;
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
    std::vector<float> floats;  // four a texel, when the image is RGBA32F
    std::vector<float> depths;
    std::vector<std::uint8_t> stencils;  // when the depth format carries stencil bits
    bool is_depth = false;
    unsigned buffer_texture = 0;  // the buffer glTexBuffer attached, 0 for none
    unsigned min_filter = GL_NEAREST;
    unsigned mag_filter = GL_NEAREST;
    unsigned wrap_s = GL_REPEAT;
    unsigned wrap_t = GL_REPEAT;
};

// A sampler object: the filter and wrap it overrides its unit's texture with.
struct SamplerObject {
    bool used = false;
    unsigned min_filter = GL_NEAREST;
    unsigned mag_filter = GL_NEAREST;
    unsigned wrap_s = GL_REPEAT;
    unsigned wrap_t = GL_REPEAT;
};

// A buffer: its bytes.
struct BufferObject {
    bool used = false;
    unsigned target = 0;
    std::vector<std::uint8_t> data;
};

// One vertex attribute's source, as glVertexAttribPointer set it.
struct AttribPointer {
    bool enabled = false;
    unsigned buffer = 0;
    int size = 4;
    unsigned type = GL_FLOAT;
    bool normalized = false;
    int stride = 0;
    std::ptrdiff_t offset = 0;
    bool integer = false;
    unsigned divisor = 0;
};

// A vertex array: its attributes and element buffer.
struct VertexArrayObject {
    bool used = false;
    std::array<AttribPointer, 16> attributes{};
    unsigned element_buffer = 0;
};

// A renderbuffer: colour, depth or stencil storage.
struct RenderbufferObject {
    bool used = false;
    int width = 0;
    int height = 0;
    bool is_depth = false;
    std::vector<std::uint32_t> pixels;
    std::vector<float> depths;
    std::vector<std::uint8_t> stencils;  // when the format carries stencil bits
};

// A framebuffer: what it draws into.
struct FramebufferObject {
    bool used = false;
    unsigned colour_texture = 0;
    unsigned colour_renderbuffer = 0;
    unsigned depth_texture = 0;
    unsigned depth_renderbuffer = 0;
};

// A shader object: its text.
struct ShaderObject {
    bool used = false;
    unsigned type = 0;
    std::string source;
};

// A program: its attached shaders' text, its kind once linked, and its uniforms.
struct ProgramObject {
    bool used = false;
    std::vector<unsigned> shaders;
    openrac::soft::ProgramKind kind = openrac::soft::ProgramKind::None;
    openrac::soft::UniformValues uniforms{};
    // The uniform blocks the world renderers ask for, by name, and the binding point each is
    // bound to: the shader reads the block's data through the point's buffer (glBindBufferBase).
    std::vector<std::string> block_names;
    std::vector<unsigned> block_bindings;
    // The named uniforms of a non-direct program (matrices, vectors, arrays), by the id
    // glGetUniformLocation gave them: soft_program.h's kNamedUniformBase plus the position here.
    struct NamedUniform {
        std::string name;
        std::vector<float> values;
    };
    std::vector<NamedUniform> named_uniforms;
};

// The objects, by GL name (the name is the index plus one).
std::vector<TextureObject>& textures() {
    static std::vector<TextureObject> objects(1);
    return objects;
}

std::vector<SamplerObject>& samplers() {
    static std::vector<SamplerObject> objects(1);
    return objects;
}

std::vector<BufferObject>& buffers() {
    static std::vector<BufferObject> objects(1);
    return objects;
}

std::vector<VertexArrayObject>& vertex_arrays() {
    static std::vector<VertexArrayObject> objects(1);
    return objects;
}

std::vector<RenderbufferObject>& renderbuffers() {
    static std::vector<RenderbufferObject> objects(1);
    return objects;
}

std::vector<FramebufferObject>& framebuffers() {
    static std::vector<FramebufferObject> objects(1);
    return objects;
}

std::vector<ShaderObject>& shader_objects() {
    static std::vector<ShaderObject> objects(1);
    return objects;
}

std::vector<ProgramObject>& program_objects() {
    static std::vector<ProgramObject> objects(1);
    return objects;
}

// A new name for `objects`, reusing a freed one.
template <typename T>
unsigned make_name(std::vector<T>& objects) {
    for (std::size_t i = 1; i < objects.size(); ++i) {
        if (!objects[i].used) {
            objects[i] = T{};
            objects[i].used = true;
            return static_cast<unsigned>(i);
        }
    }

    objects.emplace_back();
    objects.back().used = true;
    return static_cast<unsigned>(objects.size() - 1);
}

// The object of `name`, or null.
template <typename T>
T* object_at(std::vector<T>& objects, unsigned name) {
    return name != 0 && name < objects.size() && objects[name].used ? &objects[name] : nullptr;
}

// ---- state ----

// What the GL entry points have set.
struct State {
    openrac::soft::Screen screen{};
    unsigned draw_framebuffer = 0;
    unsigned read_framebuffer = 0;
    unsigned current_vertex_array = 0;
    unsigned bound_array_buffer = 0;
    unsigned bound_renderbuffer = 0;
    unsigned bound_program = 0;
    int active_unit = 0;
    std::array<unsigned, 8> bound_textures{};
    std::array<unsigned, 8> bound_samplers{};
    std::array<unsigned, 16> uniform_buffer_bindings{};
    std::array<int, 4> viewport{0, 0, 0, 0};
    std::array<int, 4> scissor_box{0, 0, 0, 0};
    bool depth_test = false;
    unsigned depth_func = GL_LESS;
    bool depth_mask = true;
    unsigned stencil_func = GL_ALWAYS;
    int stencil_ref = 0;
    unsigned stencil_value_mask = 0xFF;
    unsigned stencil_write_mask = 0xFF;
    // The stencil operations (fail, depth fail, pass), front face first.
    std::array<std::array<unsigned, 3>, 2> stencil_ops{
        {{GL_KEEP, GL_KEEP, GL_KEEP}, {GL_KEEP, GL_KEEP, GL_KEEP}}
    };
    bool blend = false;
    unsigned blend_src = GL_ONE;
    unsigned blend_dst = GL_ZERO;
    unsigned blend_src_alpha = GL_ONE;
    unsigned blend_dst_alpha = GL_ZERO;
    unsigned blend_equation = GL_FUNC_ADD;
    std::array<float, 4> blend_colour{0, 0, 0, 0};
    std::array<bool, 4> colour_mask{true, true, true, true};
    std::array<float, 4> clear_colour{0, 0, 0, 0};
    double clear_depth = 1.0;
    int clear_stencil = 0;
    std::set<unsigned> caps;
    unsigned cull_face = GL_BACK;
    unsigned front_face = GL_CCW;
    int unpack_alignment = 4;
    int pack_alignment = 4;
};

State& state() {
    static State s;
    return s;
}

// Whether GL capability `cap` is enabled.
bool cap(unsigned cap_name) {
    return state().caps.contains(cap_name);
}

// ---- views of what is drawn into and read ----

// A colour image.
struct ColourView {
    std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int pitch = 0;

    [[nodiscard]] bool valid() const { return pixels != nullptr && width > 0 && height > 0; }
};

// A depth image.
struct DepthView {
    float* depth = nullptr;
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const { return depth != nullptr && width > 0 && height > 0; }
};

// A stencil image.
struct StencilView {
    std::uint8_t* stencil = nullptr;
    int width = 0;
    int height = 0;

    [[nodiscard]] bool valid() const { return stencil != nullptr && width > 0 && height > 0; }
};

// The colour `framebuffer` draws into.
ColourView colour_view(unsigned framebuffer) {
    State& s = state();

    // 0 is the default framebuffer: the screen.
    if (framebuffer == 0) {
        return ColourView{s.screen.pixels, s.screen.width, s.screen.height, s.screen.pitch_pixels};
    }

    FramebufferObject* const fbo = object_at(framebuffers(), framebuffer);

    // A framebuffer deleted or never made has no colour.
    if (fbo == nullptr) {
        return {};
    }

    if (fbo->colour_texture != 0) {
        TextureObject* const texture = object_at(textures(), fbo->colour_texture);

        if (texture != nullptr) {
            return ColourView{texture->pixels.data(), texture->width, texture->height, texture->width};
        }
    }

    if (fbo->colour_renderbuffer != 0) {
        RenderbufferObject* const rb = object_at(renderbuffers(), fbo->colour_renderbuffer);

        if (rb != nullptr) {
            return ColourView{rb->pixels.data(), rb->width, rb->height, rb->width};
        }
    }

    return {};
}

// The depth `framebuffer` tests and writes.
DepthView depth_view(unsigned framebuffer) {
    State& s = state();

    // 0 is the default framebuffer: the screen.
    if (framebuffer == 0) {
        return DepthView{s.screen.depth, s.screen.width, s.screen.height};
    }

    FramebufferObject* const fbo = object_at(framebuffers(), framebuffer);

    // A framebuffer deleted or never made has no depth.
    if (fbo == nullptr) {
        return {};
    }

    if (fbo->depth_renderbuffer != 0) {
        RenderbufferObject* const rb = object_at(renderbuffers(), fbo->depth_renderbuffer);

        if (rb != nullptr && rb->is_depth) {
            return DepthView{rb->depths.data(), rb->width, rb->height};
        }
    }

    if (fbo->depth_texture != 0) {
        TextureObject* const texture = object_at(textures(), fbo->depth_texture);

        if (texture != nullptr && texture->is_depth) {
            return DepthView{texture->depths.data(), texture->width, texture->height};
        }
    }

    return {};
}

// The stencil `framebuffer` tests and writes; none for the default framebuffer (the screen has
// no stencil buffer).
StencilView stencil_view(unsigned framebuffer) {
    FramebufferObject* const fbo = object_at(framebuffers(), framebuffer);

    // A framebuffer deleted or never made has no stencil.
    if (fbo == nullptr) {
        return {};
    }

    if (fbo->depth_renderbuffer != 0) {
        RenderbufferObject* const rb = object_at(renderbuffers(), fbo->depth_renderbuffer);

        if (rb != nullptr) {
            return StencilView{rb->stencils.data(), rb->width, rb->height};
        }
    }

    if (fbo->depth_texture != 0) {
        TextureObject* const texture = object_at(textures(), fbo->depth_texture);

        if (texture != nullptr) {
            return StencilView{texture->stencils.data(), texture->width, texture->height};
        }
    }

    return {};
}

// The texture bound to `unit`, or null.
TextureObject* bound_texture(unsigned unit) {
    return object_at(textures(), state().bound_textures[unit]);
}

// The sampler bound to `unit`, or null.
SamplerObject* bound_sampler(unsigned unit) {
    return object_at(samplers(), state().bound_samplers[unit]);
}

// The program in use, or null.
ProgramObject* current_program_object() {
    return object_at(program_objects(), state().bound_program);
}

// The named uniform `name` of the program in use, or null.
const std::vector<float>* named_uniform(const char* name) {
    const ProgramObject* const program = current_program_object();
    if (program == nullptr || name == nullptr) {
        return nullptr;
    }

    for (const ProgramObject::NamedUniform& uniform : program->named_uniforms) {
        if (uniform.name == name) {
            return &uniform.values;
        }
    }

    return nullptr;
}

// A uniform's slot of the program in use, or null.
float* uniform_slot(GLint location, int components) {
    ProgramObject* const program = current_program_object();

    // No program, or an absent uniform: GL ignores the write.
    if (program == nullptr || location < 0
        || static_cast<std::size_t>(location) >= openrac::soft::kUniformCount) {
        return nullptr;
    }

    (void)components;
    return program->uniforms[static_cast<std::size_t>(location)].data();
}

// ---- value helpers ----

// A float clamped to a byte, rounded.
std::uint32_t byte_of(float value) {
    return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

// One channel of an 0xAARRGGBB pixel.
float channel_of(std::uint32_t pixel, unsigned shift) {
    return static_cast<float>((pixel >> shift) & 0xFFu);
}

// The size of one component of an attribute type in bytes, 0 for an unknown type.
int component_size(unsigned type) {
    switch (type) {
        case GL_UNSIGNED_BYTE:
            return 1;
        case GL_SHORT:
        case GL_UNSIGNED_SHORT:
            return 2;
        case GL_INT:
        case GL_UNSIGNED_INT:
        case GL_FLOAT:
            return 4;
        default:
            return 0;
    }
}

// One component of a vertex attribute, as a float.
float read_component(const std::uint8_t* data, std::size_t size, unsigned type, bool normalized) {
    switch (type) {
        case GL_UNSIGNED_BYTE: {
            if (size < 1) {
                return 0;
            }
            const float value = static_cast<float>(*data);
            return normalized ? value / 255.0f : value;
        }
        case GL_SHORT: {
            if (size < 2) {
                return 0;
            }
            std::int16_t value = 0;
            std::memcpy(&value, data, 2);
            return normalized ? std::max(static_cast<float>(value) / 32767.0f, -1.0f)
                              : static_cast<float>(value);
        }
        case GL_UNSIGNED_SHORT: {
            if (size < 2) {
                return 0;
            }
            std::uint16_t value = 0;
            std::memcpy(&value, data, 2);
            return normalized ? static_cast<float>(value) / 65535.0f : static_cast<float>(value);
        }
        case GL_INT: {
            if (size < 4) {
                return 0;
            }
            std::int32_t value = 0;
            std::memcpy(&value, data, 4);
            return static_cast<float>(value);
        }
        case GL_UNSIGNED_INT: {
            if (size < 4) {
                return 0;
            }
            std::uint32_t value = 0;
            std::memcpy(&value, data, 4);
            return static_cast<float>(value);
        }
        case GL_FLOAT: {
            if (size < 4) {
                return 0;
            }
            float value = 0;
            std::memcpy(&value, data, 4);
            return value;
        }
        default:
            return 0;
    }
}

// Whether `internal_format` is a depth format.
bool depth_format(int internal_format) {
    return internal_format == GL_DEPTH_COMPONENT || internal_format == GL_DEPTH_COMPONENT24
        || internal_format == GL_DEPTH24_STENCIL8 || internal_format == GL_DEPTH_COMPONENT32F
        || internal_format == GL_DEPTH32F_STENCIL8;
}

// Whether `internal_format` carries stencil bits besides its depth: the combined formats the
// port's targets use (GL_DEPTH24_STENCIL8, or GL_DEPTH32F_STENCIL8 with the precise depth), a
// pure stencil image, or the attachment names that stand for one.
bool stencil_format(int internal_format) {
    return internal_format == GL_DEPTH24_STENCIL8 || internal_format == GL_DEPTH32F_STENCIL8
        || internal_format == GL_DEPTH_STENCIL || internal_format == GL_STENCIL_ATTACHMENT
        || internal_format == 0x8D48;  // GL_STENCIL_INDEX8
}

// The pixels of a client image as our 0xAARRGGBB, `w` by `h`.
std::vector<std::uint32_t> upload_pixels(
    int w, int h, unsigned format, unsigned type, const void* pixels
) {
    std::vector<std::uint32_t> out(static_cast<std::size_t>(std::max(w, 0)) * std::max(h, 0), 0);

    // No data: the storage is kept, zeroed.
    if (pixels == nullptr) {
        return out;
    }

    const auto* bytes = static_cast<const std::uint8_t*>(pixels);

    // RGBA bytes is the format the renderer uploads.
    if (format == GL_RGBA && type == GL_UNSIGNED_BYTE) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = static_cast<std::uint32_t>(bytes[i * 4 + 3]) << 24
                | static_cast<std::uint32_t>(bytes[i * 4 + 0]) << 16
                | static_cast<std::uint32_t>(bytes[i * 4 + 1]) << 8
                | static_cast<std::uint32_t>(bytes[i * 4 + 2]);
        }
        return out;
    }

    // RGB bytes: opaque.
    if (format == GL_RGB && type == GL_UNSIGNED_BYTE) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = 0xFF000000u | static_cast<std::uint32_t>(bytes[i * 3 + 0]) << 16
                | static_cast<std::uint32_t>(bytes[i * 3 + 1]) << 8
                | static_cast<std::uint32_t>(bytes[i * 3 + 2]);
        }
        return out;
    }

    // RG bytes: red and green, opaque.
    if (format == GL_RG && type == GL_UNSIGNED_BYTE) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = 0xFF000000u | static_cast<std::uint32_t>(bytes[i * 2 + 0]) << 16
                | static_cast<std::uint32_t>(bytes[i * 2 + 1]) << 8;
        }
        return out;
    }

    // Any other format: whatever four bytes a pixel has, as they are (never the 2D path's).
    for (std::size_t i = 0; i < out.size(); ++i) {
        std::uint32_t word = 0;
        if ((i + 1) * 4 <= static_cast<std::size_t>(w) * h * 4) {
            std::memcpy(&word, bytes + i * 4, 4);
        }
        out[i] = word;
    }
    return out;
}

// ---- the direct shader ----

// A vertex after the direct vertex shader: clip position, the varyings and the fog term.
struct VsOut {
    float x = 0;
    float y = 0;
    float z = 0;
    float w = 1;  // the clip w, for the perspective-correct interpolation
    float s = 0;
    float t = 0;
    float q = 1;
    float r = 0;
    float g = 0;
    float b = 0;
    float a = 0;
    float fog = 1;
    // The scene mesh's attributes (mesh.vert): the world normal, the screen-space fog pair and
    // the flat lit/glow flags.
    float nx = 0;
    float ny = 0;
    float nz = 0;
    float fog_w0 = 0;
    float fog_w1 = 1;
    float lit = 0;
    float glow = 0;
    // The effects' vertex colour is the chip's, times the clip w (effect.vert): the fragment
    // divides by this interpolated w.
    float colour_w = 1;
};

// Reads attribute `location` of vertex `index` from the vertex array into `out`, `count`
// components. A disabled attribute is GL's default (0, 0, 0, 1).
void read_attribute(
    const VertexArrayObject& vao, unsigned location, int index, int instance, float* out,
    int count
) {
    const AttribPointer& attribute = vao.attributes[location];
    BufferObject* const buffer = object_at(buffers(), attribute.buffer);
    const int size = component_size(attribute.type);

    // An attribute never pointed at is GL's default value.
    if (!attribute.enabled || buffer == nullptr || size == 0) {
        for (int c = 0; c < count; ++c) {
            out[c] = c == 3 ? 1.0f : 0.0f;
        }
        return;
    }

    const std::size_t stride = attribute.stride != 0
                                  ? static_cast<std::size_t>(attribute.stride)
                                  : static_cast<std::size_t>(attribute.size) * size;
    // With a divisor the attribute advances once each `divisor` instances (GL's rule), the
    // same value for every vertex of one instance.
    const std::size_t element =
        attribute.divisor != 0
            ? static_cast<std::size_t>(std::max(instance, 0)) / attribute.divisor
            : static_cast<std::size_t>(index);
    const std::size_t base = static_cast<std::size_t>(attribute.offset) + element * stride;

    for (int c = 0; c < count; ++c) {
        // Past size components a vertex attribute is (0, 0, 0, 1).
        if (c >= attribute.size) {
            out[c] = c == 3 ? 1.0f : 0.0f;
            continue;
        }

        const std::size_t at = base + static_cast<std::size_t>(c) * size;
        out[c] = at < buffer->data.size()
                     ? read_component(
                           buffer->data.data() + at, buffer->data.size() - at, attribute.type,
                           attribute.normalized
                       )
                     : 0.0f;
    }
}

// A 4x4 matrix product of two column-major matrices, `a` then `b`.
std::array<float, 16> matrix_product(const std::vector<float>& a, const std::vector<float>& b) {
    std::array<float, 16> out{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[static_cast<std::size_t>(k * 4 + row)]
                    * b[static_cast<std::size_t>(column * 4 + k)];
            }
            out[static_cast<std::size_t>(column * 4 + row)] = sum;
        }
    }
    return out;
}

// Runs the sky's vertex shader (viewer/shaders/sky.vert) on vertex `index`: the shell's position
// by the model matrix the game gave (shell), then the view-projection, as GL clips it.
VsOut run_sky_vertex(const VertexArrayObject& vao, int index, int instance) {
    VsOut out;
    float position[3] = {0, 0, 0};
    float uv[2] = {0, 0};
    float colour[4] = {1, 1, 1, 1};
    read_attribute(vao, 0, index, instance, position, 3);
    read_attribute(vao, 2, index, instance, uv, 2);
    read_attribute(vao, 3, index, instance, colour, 4);

    static const std::vector<float> identity = {
        1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1
    };
    const std::vector<float>* const view_projection = named_uniform("view_projection");
    const std::vector<float>* const shell = named_uniform("shell");
    const std::array<float, 16> mvp = matrix_product(
        view_projection != nullptr && view_projection->size() == 16 ? *view_projection : identity,
        shell != nullptr && shell->size() == 16 ? *shell : identity
    );

    float clip[4];
    for (int row = 0; row < 4; ++row) {
        clip[row] = mvp[static_cast<std::size_t>(row)] * position[0]
            + mvp[static_cast<std::size_t>(4 + row)] * position[1]
            + mvp[static_cast<std::size_t>(8 + row)] * position[2]
            + mvp[static_cast<std::size_t>(12 + row)];
    }

    const float w = clip[3];
    // The window mapping of the rasterizer takes z in [-1, 1]; the clip is 0..1 (glClipControl).
    out.x = clip[0];
    out.y = clip[1];
    out.z = 2.0f * clip[2] - w;
    out.w = w;
    out.s = uv[0];
    out.t = uv[1];
    out.q = 1;
    out.r = colour[0] * 255.0f;
    out.g = colour[1] * 255.0f;
    out.b = colour[2] * 255.0f;
    out.a = colour[3] * 255.0f;
    return out;
}

// A 4x4 matrix (column-major) times a point.
std::array<float, 4> matrix_point(const std::array<float, 16>& m, const float p[3]) {
    std::array<float, 4> out{};
    for (int row = 0; row < 4; ++row) {
        out[static_cast<std::size_t>(row)] = m[static_cast<std::size_t>(row)] * p[0]
            + m[static_cast<std::size_t>(4 + row)] * p[1]
            + m[static_cast<std::size_t>(8 + row)] * p[2]
            + m[static_cast<std::size_t>(12 + row)];
    }
    return out;
}

// A named matrix uniform, the identity when it was not set.
std::array<float, 16> matrix_uniform(const char* name) {
    std::array<float, 16> out{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (const std::vector<float>* const value = named_uniform(name);
        value != nullptr && value->size() == 16) {
        std::copy(value->begin(), value->end(), out.begin());
    }
    return out;
}

// A named vector uniform, zero when it was not set.
std::array<float, 4> vector_uniform(const char* name) {
    std::array<float, 4> out{0, 0, 0, 0};
    if (const std::vector<float>* const value = named_uniform(name); value != nullptr) {
        for (std::size_t i = 0; i < std::min<std::size_t>(value->size(), 4); ++i) {
            out[i] = (*value)[i];
        }
    }
    return out;
}

// A named int uniform (GL keeps ints as floats here).
int int_uniform(const char* name) {
    const std::vector<float>* const value = named_uniform(name);
    return value != nullptr && !value->empty() ? static_cast<int>((*value)[0]) : 0;
}

// The texel of a texture bound to the unit a sampler uniform names, at (x, y) as texelFetch
// reads it (no filtering); 0 outside the image.
std::uint32_t texel_fetch(const char* sampler, int x, int y) {
    const std::vector<float>* const unit = named_uniform(sampler);
    TextureObject* const texture = bound_texture(
        unit != nullptr && !unit->empty() ? static_cast<unsigned>((*unit)[0]) : 0u
    );
    if (texture == nullptr || x < 0 || y < 0 || x >= texture->width || y >= texture->height) {
        return 0;
    }
    const std::size_t at = static_cast<std::size_t>(y) * texture->width + x;
    return at < texture->pixels.size() ? texture->pixels[at] : 0;
}

// The four components of a texel of the texture bound to `sampler`'s unit, as texelFetch reads
// them: a float image (RGBA32F) as it was uploaded; a 0xAARRGGBB one as its channels over 255.
void texel_fetch4(const char* sampler, int x, int y, float out[4]) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[3] = 0.0f;
    const std::vector<float>* const unit = named_uniform(sampler);
    TextureObject* const texture = bound_texture(
        unit != nullptr && !unit->empty() ? static_cast<unsigned>((*unit)[0]) : 0u
    );
    if (texture == nullptr || x < 0 || y < 0 || x >= texture->width || y >= texture->height) {
        return;
    }
    const std::size_t at = static_cast<std::size_t>(y) * texture->width + x;
    if (at * 4 + 3 < texture->floats.size()) {
        for (int i = 0; i < 4; ++i) {
            out[i] = texture->floats[at * 4 + i];
        }
        return;
    }
    if (at < texture->pixels.size()) {
        const std::uint32_t pixel = texture->pixels[at];
        out[0] = channel_of(pixel, 16) / 255.0f;
        out[1] = channel_of(pixel, 8) / 255.0f;
        out[2] = channel_of(pixel, 0) / 255.0f;
        out[3] = channel_of(pixel, 24) / 255.0f;
    }
}

// Runs the scene mesh's vertex shader (viewer/shaders/mesh.vert) for the static colour variants:
// the placed geometry by its model matrix, the tie light texture, the fog term in screen space.
VsOut run_mesh_vertex(const VertexArrayObject& vao, int index, int instance) {
    VsOut out;
    float position[3] = {0, 0, 0};
    float normal[3] = {0, 0, 0};
    float uv[2] = {0, 0};
    float colour[4] = {1, 1, 1, 1};
    float model_values[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float tint[4] = {1, 1, 1, 1};
    float light_slot = 0;
    float lights = 0;
    float moby_light[4] = {0, 0, 0, 0};
    float moby_ambient[4] = {0, 0, 0, 0};
    read_attribute(vao, 0, index, instance, position, 3);
    read_attribute(vao, 1, index, instance, normal, 3);
    read_attribute(vao, 2, index, instance, uv, 2);
    read_attribute(vao, 3, index, instance, colour, 4);
    for (unsigned column = 0; column < 4; ++column) {
        read_attribute(vao, 4 + column, index, instance, model_values + column * 4, 4);
    }
    read_attribute(vao, 8, index, instance, tint, 4);
    read_attribute(vao, 12, index, instance, &light_slot, 1);
    read_attribute(vao, 13, index, instance, &lights, 1);
    read_attribute(vao, 14, index, instance, moby_light, 4);
    read_attribute(vao, 15, index, instance, moby_ambient, 4);

    std::array<float, 16> model{};
    std::copy(model_values, model_values + 16, model.begin());
    const std::array<float, 16> view_projection = matrix_uniform("view_projection");
    const std::array<float, 16> view = matrix_uniform("view");

    const std::array<float, 4> world = matrix_point(model, position);
    const std::array<float, 4> clip = matrix_point(view_projection, world.data());
    const float w = clip[3];

    out.x = clip[0];
    out.y = clip[1];
    out.z = 2.0f * clip[2] - w;
    out.w = w;
    out.s = uv[0];
    out.t = uv[1];
    out.q = 1;

    // v_colour, then the lit tie's light texture or the moby's light sets, as the shader does.
    float vertex_colour[4] = {colour[0] * tint[0], colour[1] * tint[1], colour[2] * tint[2],
                              colour[3] * tint[3]};
    out.lit = 0;
    out.glow = 0;
    if (lights >= 0.0f && light_slot >= 0.0f) {
        const int texel = static_cast<int>(lights + 0.5f) + static_cast<int>(light_slot + 0.5f);
        const std::uint32_t word = texel_fetch("light_texture", texel % 1024, texel / 1024);
        vertex_colour[0] = channel_of(word, 16) / 255.0f * (255.0f / 128.0f) * tint[0];
        vertex_colour[1] = channel_of(word, 8) / 255.0f * (255.0f / 128.0f) * tint[1];
        vertex_colour[2] = channel_of(word, 0) / 255.0f * (255.0f / 128.0f) * tint[2];
        vertex_colour[3] = channel_of(word, 24) / 255.0f * (255.0f / 128.0f) * tint[3];
        out.lit = 1;
    }
    out.r = vertex_colour[0];
    out.g = vertex_colour[1];
    out.b = vertex_colour[2];
    out.a = vertex_colour[3];

    // v_normal = mat3(model) * n.
    out.nx = model[0] * normal[0] + model[4] * normal[1] + model[8] * normal[2];
    out.ny = model[1] * normal[0] + model[5] * normal[1] + model[9] * normal[2];
    out.nz = model[2] * normal[0] + model[6] * normal[1] + model[10] * normal[2];

    // The game's fog line: depth x slope + offset, clamped, then a screen-space term.
    const std::array<float, 4> fog_params = vector_uniform("fog_params");
    const std::array<float, 4> eye = matrix_point(view, world.data());
    const float depth = -eye[2] * 1024.0f;
    const float clamped = std::clamp(
        depth * fog_params[0] + fog_params[1], fog_params[2], fog_params[3]
    );
    const float fog = std::trunc(clamped) / 255.0f;
    out.fog_w0 = fog * w;
    out.fog_w1 = w;
    return out;
}

// A vec4 of the array uniform `name` at `index` (a light set's colour or direction).
std::array<float, 4> array_uniform(const char* name, int index) {
    std::array<float, 4> out{0, 0, 0, 0};
    if (const std::vector<float>* const values = named_uniform(name); values != nullptr) {
        const std::size_t at = static_cast<std::size_t>(index) * 4;
        for (std::size_t i = 0; i < 4 && at + i < values->size(); ++i) {
            out[i] = (*values)[at + i];
        }
    }
    return out;
}

// `v` scaled to unit length, a zero staying zero (mesh.vert's vu_unit).
std::array<float, 3> unit(const std::array<float, 3>& v) {
    const float d = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (d <= 0.0f) {
        return {0, 0, 0};
    }
    const float inverse = 1.0f / std::sqrt(d);
    return {v[0] * inverse, v[1] * inverse, v[2] * inverse};
}

// The joint matrix `index` of the palette texture: four columns, each a texel.
std::array<float, 16> joint_matrix(int index) {
    constexpr int kPaletteWidth = 1024;
    std::array<float, 16> out{};
    for (int column = 0; column < 4; ++column) {
        const int texel = 4 * index + column;
        float values[4] = {0, 0, 0, 0};
        texel_fetch4("palette_texture", texel % kPaletteWidth, texel / kPaletteWidth, values);
        for (int row = 0; row < 4; ++row) {
            out[static_cast<std::size_t>(column) * 4 + row] = values[row];
        }
    }
    return out;
}

// Runs the scene mesh's vertex shader (mesh.vert) for a live moby: skinned by the joint
// palette, lit by its light sets, fogged in screen space.
VsOut run_mesh_moby_vertex(const VertexArrayObject& vao, int index, int instance, bool specialised) {
    VsOut out;
    float position[3] = {0, 0, 0};
    float normal[3] = {0, 0, 0};
    float uv[2] = {0, 0};
    float colour[4] = {1, 1, 1, 1};
    float model_values[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float tint[4] = {1, 1, 1, 1};
    float palette = -1;
    float joints[4] = {0, 0, 0, 0};
    float weights[4] = {0, 0, 0, 0};
    float light_slot = 0;
    float lights = 0;
    float moby_light[4] = {0, 0, 0, 0};
    float moby_ambient[4] = {0, 0, 0, 0};
    read_attribute(vao, 0, index, instance, position, 3);
    read_attribute(vao, 1, index, instance, normal, 3);
    read_attribute(vao, 2, index, instance, uv, 2);
    read_attribute(vao, 3, index, instance, colour, 4);
    for (unsigned column = 0; column < 4; ++column) {
        read_attribute(vao, 4 + column, index, instance, model_values + column * 4, 4);
    }
    read_attribute(vao, 8, index, instance, tint, 4);
    read_attribute(vao, 9, index, instance, &palette, 1);
    read_attribute(vao, 10, index, instance, joints, 4);
    read_attribute(vao, 11, index, instance, weights, 4);
    read_attribute(vao, 12, index, instance, &light_slot, 1);
    read_attribute(vao, 13, index, instance, &lights, 1);
    read_attribute(vao, 14, index, instance, moby_light, 4);
    read_attribute(vao, 15, index, instance, moby_ambient, 4);

    std::array<float, 16> model{};
    std::copy(model_values, model_values + 16, model.begin());
    const std::array<float, 16> view_projection = matrix_uniform("view_projection");
    const std::array<float, 16> view = matrix_uniform("view");

    // The skinned vertex: the weighted sum of its joints' matrices, as the palette holds them.
    std::array<float, 3> p = {position[0], position[1], position[2]};
    std::array<float, 3> n = {normal[0], normal[1], normal[2]};
    const float total = weights[0] + weights[1] + weights[2] + weights[3];
    if (int_uniform("skinning") != 0 && palette >= 0.0f && total > 0.0f) {
        const int base = static_cast<int>(palette + 0.5f);
        std::array<float, 16> skin{};
        for (int j = 0; j < 4; ++j) {
            const std::array<float, 16> matrix =
                joint_matrix(base + static_cast<int>(joints[j] + 0.5f));
            for (std::size_t i = 0; i < 16; ++i) {
                skin[i] += weights[j] * matrix[i];
            }
        }
        const std::array<float, 4> skinned = matrix_point(skin, position);
        p = {skinned[0], skinned[1], skinned[2]};
        // n = mat3(skin) * n, column-major as the matrix is.
        std::array<float, 3> rotated = {0, 0, 0};
        for (std::size_t row = 0; row < 3; ++row) {
            rotated[row] = skin[row] * n[0] + skin[4 + row] * n[1] + skin[8 + row] * n[2];
        }
        n = rotated;
    }

    const std::array<float, 4> world = matrix_point(model, p.data());
    const std::array<float, 4> clip = matrix_point(view_projection, world.data());
    const float w = clip[3];

    out.x = clip[0];
    out.y = clip[1];
    out.z = 2.0f * clip[2] - w;
    out.w = w;
    out.s = uv[0];
    out.t = uv[1];
    out.q = 1;

    // The world normal, for the light sets and the sun.
    std::array<float, 3> world_normal = {0, 0, 0};
    for (std::size_t row = 0; row < 3; ++row) {
        world_normal[row] = model[row] * n[0] + model[4 + row] * n[1] + model[8 + row] * n[2];
    }

    // The moby's colour, lit as MobyProc and its VU0 pass light it: its set's two directional
    // lights (or two sets cross-faded) with the leaky back clamp, plus the ambient, times the
    // vertex's multiplier (all 0x80 = 1.0).
    float vertex_colour[4] = {colour[0] * tint[0], colour[1] * tint[1], colour[2] * tint[2],
                              colour[3] * tint[3]};
    out.lit = 0;
    out.glow = 0;
    if (std::abs(moby_light[3]) > 0.5f) {
        const int s0 = (static_cast<int>(moby_light[0] + 0.5f) & 15) * 4;
        const int s1 = (static_cast<int>(moby_light[1] + 0.5f) & 15) * 4;
        const float t = moby_light[2];
        std::array<float, 4> ca = array_uniform("light_sets", s0);
        std::array<float, 4> cb = array_uniform("light_sets", s0 + 2);
        std::array<float, 3> da = {array_uniform("light_sets", s0 + 1)[0],
                                  array_uniform("light_sets", s0 + 1)[1],
                                  array_uniform("light_sets", s0 + 1)[2]};
        std::array<float, 3> db = {array_uniform("light_sets", s0 + 3)[0],
                                  array_uniform("light_sets", s0 + 3)[1],
                                  array_uniform("light_sets", s0 + 3)[2]};
        if (t > 0.0f) {
            const std::array<float, 4> ca1 = array_uniform("light_sets", s1);
            const std::array<float, 4> cb1 = array_uniform("light_sets", s1 + 2);
            const std::array<float, 4> da1 = array_uniform("light_sets", s1 + 1);
            const std::array<float, 4> db1 = array_uniform("light_sets", s1 + 3);
            for (int i = 0; i < 4; ++i) {
                ca[i] = ca[i] * (1.0f - t) + ca1[i] * t;
                cb[i] = cb[i] * (1.0f - t) + cb1[i] * t;
            }
            const std::array<float, 3> da_mixed = {
                da[0] * (1.0f - t) + da1[0] * t, da[1] * (1.0f - t) + da1[1] * t,
                da[2] * (1.0f - t) + da1[2] * t};
            const std::array<float, 3> db_mixed = {
                db[0] * (1.0f - t) + db1[0] * t, db[1] * (1.0f - t) + db1[1] * t,
                db[2] * (1.0f - t) + db1[2] * t};
            da = unit(da_mixed);
            db = unit(db_mixed);
        }
        const std::array<float, 3> nw = unit(world_normal);
        float fa = -(da[0] * nw[0] + da[1] * nw[1] + da[2] * nw[2]);
        float fb = -(db[0] * nw[0] + db[1] * nw[1] + db[2] * nw[2]);
        fa = std::max(fa, -std::abs(ca[3]) * fa);
        fb = std::max(fb, -std::abs(cb[3]) * fb);
        std::array<float, 3> lit = {moby_ambient[0] + ca[0] * fa + cb[0] * fb,
                                   moby_ambient[1] + ca[1] * fa + cb[1] * fb,
                                   moby_ambient[2] + ca[2] * fa + cb[2] * fb};
        const int point = (static_cast<int>(moby_light[0] + 0.5f) >> 8) - 1;
        if (point >= 0 && point < 32) {
            const std::array<float, 4> colour_at = array_uniform("moby_point_lights", 2 * point);
            const std::array<float, 4> direction_at =
                array_uniform("moby_point_lights", 2 * point + 1);
            const float d = std::max(
                -(direction_at[0] * nw[0] + direction_at[1] * nw[1] + direction_at[2] * nw[2]),
                0.0f
            );
            for (int i = 0; i < 3; ++i) {
                lit[static_cast<std::size_t>(i)] += colour_at[static_cast<std::size_t>(i)] * d;
            }
        }
        constexpr float kMax = 255.0f / 128.0f;
        vertex_colour[0] = std::min(lit[0] * colour[0], kMax) * tint[0];
        vertex_colour[1] = std::min(lit[1] * colour[1], kMax) * tint[1];
        vertex_colour[2] = std::min(lit[2] * colour[2], kMax) * tint[2];
        vertex_colour[3] = colour[3] * tint[3];

        // A glow packet's vertex (slot -2) of a moby whose mode has 0x10: its glow RGB, unlit.
        if (light_slot < -1.5f && moby_ambient[3] > 0.5f) {
            const int glow = static_cast<int>(std::round(moby_ambient[3])) - 1;
            vertex_colour[0] = static_cast<float>(glow & 255) / 128.0f * tint[0];
            vertex_colour[1] = static_cast<float>((glow >> 8) & 255) / 128.0f * tint[1];
            vertex_colour[2] = static_cast<float>((glow >> 16) & 255) / 128.0f * tint[2];
            vertex_colour[3] = 1.0f * tint[3];
            out.glow = 1;
        }
        out.lit = 1;
    }
    out.r = vertex_colour[0];
    out.g = vertex_colour[1];
    out.b = vertex_colour[2];
    out.a = vertex_colour[3];

    // The fog pair, as the static path: the game's fog line in screen space.
    const std::array<float, 4> fog_params = vector_uniform("fog_params");
    const std::array<float, 4> eye = matrix_point(view, world.data());
    const float depth = -eye[2] * 1024.0f;
    const float clamped = std::clamp(
        depth * fog_params[0] + fog_params[1], fog_params[2], fog_params[3]
    );
    const float fog = std::trunc(clamped) / 255.0f;
    out.fog_w0 = fog * w;
    out.fog_w1 = w;

    // The metal ("shine") pass, which only the general mesh has: the sphere-mapped texture
    // coordinates from the eye-space normal and the alpha the moby's shine distance gates.
    if (!specialised && int_uniform("metal_pass") != 0) {
        // A separate pane uses its actual depth and only the instance's fade.
        if (int_uniform("object_thin_glass") != 0) {
            out.r = 1;
            out.g = 1;
            out.b = 1;
            out.a = tint[3];
            return out;
        }
        const std::array<float, 3> nw = unit(world_normal);
        std::array<float, 3> eye_normal = {0, 0, 0};
        for (std::size_t row = 0; row < 3; ++row) {
            eye_normal[row] = view[row] * nw[0] + view[4 + row] * nw[1] + view[8 + row] * nw[2];
        }
        const std::array<float, 3> e = unit(eye_normal);
        // st = (e.xy + 1) / 2, t growing downward.
        out.s = e[0] * 0.5f + 0.5f;
        out.t = 0.5f - e[1] * 0.5f;
        // MobyProc's gate min(((distance << 10) - depth) >> 7, 0x80): full up to 16 game units
        // nearer than the moby's shine distance, none past it.
        const float moby_code = lights < -0.5f ? -lights - 1.0f : 0.0f;
        const float shine_distance = moby_code - 512.0f * std::floor(moby_code / 512.0f + 0.001f);
        const float reach = shine_distance > 0.5f ? shine_distance : 24.0f;
        const float centre =
            -(view[2] * model[12] + view[6] * model[13] + view[10] * model[14] + view[14]);
        const float shine = std::clamp((reach - centre) / 16.0f, 0.0f, 1.0f);
        out.r = 112.0f / 128.0f;
        out.g = 112.0f / 128.0f;
        out.b = 112.0f / 128.0f;
        out.a = shine;
        out.lit = 1;
        out.glow = 0;
    }
    return out;
}

// Runs mesh_depth.vert for a moby or a static piece: the position (skinned by the palette when
// the mesh is not rigid) and, unless the solid variant, the texture coordinates and the alpha the
// fragment tests against. The fragment writes no colour (the depth pass masks it).
VsOut run_mesh_depth_vertex(const VertexArrayObject& vao, int index, int instance, bool solid) {
    VsOut out;
    float position[3] = {0, 0, 0};
    float model_values[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float palette = -1;
    float joints[4] = {0, 0, 0, 0};
    float weights[4] = {0, 0, 0, 0};
    float moby_light[4] = {0, 0, 0, 0};
    read_attribute(vao, 0, index, instance, position, 3);
    for (unsigned column = 0; column < 4; ++column) {
        read_attribute(vao, 4 + column, index, instance, model_values + column * 4, 4);
    }
    read_attribute(vao, 9, index, instance, &palette, 1);
    read_attribute(vao, 10, index, instance, joints, 4);
    read_attribute(vao, 11, index, instance, weights, 4);
    read_attribute(vao, 14, index, instance, moby_light, 4);

    std::array<float, 16> model{};
    std::copy(model_values, model_values + 16, model.begin());
    const std::array<float, 16> view_projection = matrix_uniform("view_projection");

    // The same skinning as the colour path: the position has to agree with it exactly.
    std::array<float, 3> p = {position[0], position[1], position[2]};
    const float total = weights[0] + weights[1] + weights[2] + weights[3];
    if (int_uniform("skinning") != 0 && palette >= 0.0f && total > 0.0f) {
        const int base = static_cast<int>(palette + 0.5f);
        std::array<float, 16> skin{};
        for (int j = 0; j < 4; ++j) {
            const std::array<float, 16> matrix =
                joint_matrix(base + static_cast<int>(joints[j] + 0.5f));
            for (std::size_t i = 0; i < 16; ++i) {
                skin[i] += weights[j] * matrix[i];
            }
        }
        const std::array<float, 4> skinned = matrix_point(skin, position);
        p = {skinned[0], skinned[1], skinned[2]};
    }

    const std::array<float, 4> world = matrix_point(model, p.data());
    const std::array<float, 4> clip = matrix_point(view_projection, world.data());
    out.x = clip[0];
    out.y = clip[1];
    out.z = 2.0f * clip[2] - clip[3];
    out.w = clip[3];
    out.q = 1;

    // The solid variant stops here: no colour, no texture, no discards.
    if (solid) {
        return out;
    }

    float uv[2] = {0, 0};
    float colour[4] = {1, 1, 1, 1};
    float tint[4] = {1, 1, 1, 1};
    float light_slot = 0;
    float lights = 0;
    float moby_ambient[4] = {0, 0, 0, 0};
    read_attribute(vao, 2, index, instance, uv, 2);
    read_attribute(vao, 3, index, instance, colour, 4);
    read_attribute(vao, 8, index, instance, tint, 4);
    read_attribute(vao, 12, index, instance, &light_slot, 1);
    read_attribute(vao, 13, index, instance, &lights, 1);
    read_attribute(vao, 15, index, instance, moby_ambient, 4);
    out.s = uv[0];
    out.t = uv[1];

    // v_alpha and v_glow, as mesh_depth.vert has them.
    float alpha = colour[3] * tint[3];
    if (lights >= 0.0f && light_slot >= 0.0f) {
        const int texel = static_cast<int>(lights + 0.5f) + static_cast<int>(light_slot + 0.5f);
        const std::uint32_t word = texel_fetch("light_texture", texel % 1024, texel / 1024);
        alpha = static_cast<float>(word >> 24) / 255.0f * (255.0f / 128.0f) * tint[3];
    }
    if (std::abs(moby_light[3]) > 0.5f) {
        alpha = colour[3] * tint[3];
    }
    const int glow =
        std::abs(moby_light[3]) > 0.5f && light_slot < -1.5f && moby_ambient[3] > 0.5f ? 1 : 0;
    if (glow != 0) {
        alpha = tint[3];
    }
    out.a = alpha;
    out.glow = static_cast<float>(glow);
    return out;
}

// Runs effect.vert: the world position through the game's camera, the chip's vertex colour
// times the clip w (the GS shades linearly on the screen, so the fragment divides it back) and
// the fog line.
VsOut run_effect_vertex(const VertexArrayObject& vao, int index, int instance) {
    VsOut out;
    float position[3] = {0, 0, 0};
    float st[2] = {0, 0};
    float colour[4] = {1, 1, 1, 1};
    read_attribute(vao, 0, index, instance, position, 3);
    read_attribute(vao, 1, index, instance, st, 2);
    read_attribute(vao, 2, index, instance, colour, 4);

    const std::array<float, 16> view_projection = matrix_uniform("view_projection");
    const std::array<float, 16> view = matrix_uniform("view");
    const std::array<float, 4> fog_line = vector_uniform("fog_line");

    const std::array<float, 4> world = {position[0], position[1], position[2], 1.0f};
    const std::array<float, 4> clip = matrix_point(view_projection, world.data());
    const float w = clip[3];
    out.x = clip[0];
    out.y = clip[1];
    out.z = 2.0f * clip[2] - w;
    out.w = w;
    out.s = st[0];
    out.t = st[1];
    out.q = 1;
    out.r = colour[0] * 255.0f * w;
    out.g = colour[1] * 255.0f * w;
    out.b = colour[2] * 255.0f * w;
    out.a = colour[3] * 255.0f * w;
    out.colour_w = w;

    const std::array<float, 4> eye = matrix_point(view, world.data());
    const float depth = -eye[2] * 1024.0f;
    const float lower = std::min(fog_line[2], fog_line[3]);
    const float upper = std::max(fog_line[2], fog_line[3]);
    out.fog = std::trunc(std::clamp(depth * fog_line[0] + fog_line[1], lower, upper)) / 255.0f;
    return out;
}

// The shadow's alpha in the chip's units (128 = 1): the fragment's opacity, 0..1.
float shadow_opacity() {
    const std::vector<float>* const value = named_uniform("opacity");
    const float opacity = value != nullptr && !value->empty() ? (*value)[0] : 1.0f;
    return std::clamp(opacity, 0.0f, 1.0f) * 128.0f;
}

// Runs shadow.vert for a shadow volume: the camera's view-projection, the far cap kept at
// the far plane (the reversed depth's z held at -w).
VsOut run_shadow_volume_vertex(const VertexArrayObject& vao, int index, int instance) {
    VsOut out;
    float position[3] = {0, 0, 0};
    read_attribute(vao, 0, index, instance, position, 3);

    const std::array<float, 16> view_projection = matrix_uniform("view_projection");
    const std::array<float, 4> clip = matrix_point(view_projection, position);
    const float w = clip[3];

    out.x = clip[0];
    out.y = clip[1];
    out.z = 2.0f * std::max(clip[2], -w) - w;
    out.w = w;
    out.q = 1;
    // shadow.frag: black, at the pass's opacity.
    out.a = shadow_opacity();
    return out;
}

// Runs shadow_composite.vert: the full-screen triangle from gl_VertexID.
VsOut run_shadow_composite_vertex(int index) {
    VsOut out;
    const float px = static_cast<float>((index << 1) & 2);
    const float py = static_cast<float>(index & 2);
    out.x = px * 2.0f - 1.0f;
    out.y = py * 2.0f - 1.0f;
    out.z = -1.0f;  // gl_Position.z = 0 under zero-to-one: the window's depth 0
    out.w = 1.0f;
    out.q = 1;
    out.a = shadow_opacity();
    return out;
}

// Runs the current program's vertex shader on vertex `index` of the vertex array.
VsOut run_vertex_shader(const VertexArrayObject& vao, int index, int instance) {
    const openrac::soft::ProgramKind kind = openrac::soft::active_program_kind();
    if (kind == openrac::soft::ProgramKind::ShadowVolume) {
        return run_shadow_volume_vertex(vao, index, instance);
    }
    if (kind == openrac::soft::ProgramKind::ShadowComposite) {
        return run_shadow_composite_vertex(index);
    }
    if (kind == openrac::soft::ProgramKind::Sky) {
        return run_sky_vertex(vao, index, instance);
    }
    if (kind == openrac::soft::ProgramKind::MeshSolid
        || kind == openrac::soft::ProgramKind::MeshAlpha) {
        return run_mesh_vertex(vao, index, instance);
    }
    if (kind == openrac::soft::ProgramKind::MeshMoby
        || kind == openrac::soft::ProgramKind::Mesh) {
        return run_mesh_moby_vertex(
            vao, index, instance, kind == openrac::soft::ProgramKind::MeshMoby
        );
    }
    if (kind == openrac::soft::ProgramKind::MeshDepth
        || kind == openrac::soft::ProgramKind::MeshDepthSolid) {
        return run_mesh_depth_vertex(
            vao, index, instance, kind == openrac::soft::ProgramKind::MeshDepthSolid
        );
    }
    if (kind == openrac::soft::ProgramKind::Effect) {
        return run_effect_vertex(vao, index, instance);
    }

    const openrac::soft::UniformValues& uniforms = openrac::soft::active_uniforms();
    VsOut out;
    float position[3] = {0, 0, 0};
    float stq[3] = {0, 0, 1};
    float colour[4] = {1, 1, 1, 1};
    float fog = 1;

    read_attribute(vao, 0, index, instance, position, 3);
    read_attribute(vao, 1, index, instance, stq, 3);
    read_attribute(vao, 2, index, instance, colour, 4);
    read_attribute(vao, 3, index, instance, &fog, 1);

    // gl_Position = vec4(position.xy + pixel_offset, position.z, 1.0)
    out.x = position[0] + uniforms[openrac::soft::kPixelOffset][0];
    out.y = position[1] + uniforms[openrac::soft::kPixelOffset][1];
    out.z = position[2];
    out.s = stq[0];
    out.t = stq[1];
    out.q = stq[2];
    // v_colour = colour * 255; v_fog = fog.
    out.r = colour[0] * 255.0f;
    out.g = colour[1] * 255.0f;
    out.b = colour[2] * 255.0f;
    out.a = colour[3] * 255.0f;
    out.fog = fog;
    return out;
}

// Fills the rasterizer's state from GL's and the active program's uniforms.
openrac::soft::DrawState draw_state() {
    State& s = state();
    const openrac::soft::UniformValues& uniforms = openrac::soft::active_uniforms();
    openrac::soft::DrawState out;

    out.gl_state = true;
    out.textured = uniforms[openrac::soft::kTextured][0] != 0.0f;
    // The effects' fragment is the direct one; their colour is divided per pixel by the w the
    // vertex multiplied it by.
    out.effect = openrac::soft::active_program_kind() == openrac::soft::ProgramKind::Effect;
    if (openrac::soft::active_program_kind() == openrac::soft::ProgramKind::Sky) {
        // The sky's fragment: the texel times the vertex colour times the tint (soft_raster.cpp).
        // Its alpha is the texel's own, not the GS alpha scale the direct shader applies.
        out.program = 1;
        out.textured = true;
        out.tex_alpha_scale = 1.0f;
        if (const std::vector<float>* const tint = named_uniform("sky_tint");
            tint != nullptr && tint->size() >= 3) {
            out.sky_tint[0] = (*tint)[0];
            out.sky_tint[1] = (*tint)[1];
            out.sky_tint[2] = (*tint)[2];
        }
    }
    out.tcc = uniforms[openrac::soft::kTcc][0] != 0.0f;
    out.combine = static_cast<openrac::soft::TextureFunction>(
        static_cast<int>(uniforms[openrac::soft::kTfx][0])
    );
    const openrac::soft::ProgramKind program_kind = openrac::soft::active_program_kind();
    if (program_kind == openrac::soft::ProgramKind::MeshSolid
        || program_kind == openrac::soft::ProgramKind::MeshAlpha
        || program_kind == openrac::soft::ProgramKind::MeshTranslucent
        || program_kind == openrac::soft::ProgramKind::MeshMoby
        || program_kind == openrac::soft::ProgramKind::Mesh
        || program_kind == openrac::soft::ProgramKind::MeshDepth
        || program_kind == openrac::soft::ProgramKind::MeshDepthSolid) {
        // The scene mesh's fragment: its controls. 2 solid static, 3 alpha static, 4 a live
        // moby, 5 the solid depth, 6 the general program, 7 the depth with alpha discards.
        out.program = program_kind == openrac::soft::ProgramKind::MeshSolid
                          ? 2
                          : (program_kind == openrac::soft::ProgramKind::MeshAlpha
                             || program_kind == openrac::soft::ProgramKind::MeshTranslucent)
                              ? 3
                              : program_kind == openrac::soft::ProgramKind::MeshMoby
                                  ? 4
                                  : program_kind == openrac::soft::ProgramKind::MeshDepthSolid
                                      ? 5
                                      : program_kind == openrac::soft::ProgramKind::MeshDepth
                                          ? 7
                                          : 6;
        // The solid depth pass has no texture; every other mesh program samples one.
        out.textured = program_kind != openrac::soft::ProgramKind::MeshDepthSolid;
        const auto set_vector = [](const char* name, float* values) {
            if (const std::vector<float>* const value = named_uniform(name); value != nullptr) {
                for (std::size_t i = 0; i < std::min<std::size_t>(value->size(), 4); ++i) {
                    values[i] = (*value)[i];
                }
            }
        };
        const auto set_int = [](const char* name) {
            const std::vector<float>* const value = named_uniform(name);
            return value != nullptr && !value->empty() ? static_cast<int>((*value)[0]) : 0;
        };
        set_vector("material_colour", out.mesh.material_colour);
        set_vector("fog_colour", out.mesh.fog_colour);
        out.mesh.cutout = set_int("cutout");
        out.mesh.lighting = set_int("lighting");
        out.mesh.translucent_pass = set_int("translucent_pass");
        out.mesh.glow_pass = set_int("glow_pass");
        out.mesh.glow_split = set_int("glow_split");
        out.mesh.opacity_split = set_int("opacity_split");
        out.mesh.effect_pass = set_int("effect_pass");
        out.mesh.effect_additive = set_int("effect_additive");
        if (const std::vector<float>* const reference = named_uniform("effect_reference");
            reference != nullptr && !reference->empty()) {
            out.mesh.effect_reference = (*reference)[0];
        }
        if (program_kind == openrac::soft::ProgramKind::MeshTranslucent) {
            // The translucent pass is a compile-time constant in its fragment: no uniform to read.
            out.mesh.translucent_pass = 1;
        }
    }

    // The sky's alpha is the texel's own, not the GS alpha scale the direct shader applies.
    out.tex_alpha_scale = out.program != 0 ? 1.0f : uniforms[openrac::soft::kTexAlphaScale][0];
    out.fog = uniforms[openrac::soft::kFogEnable][0] != 0.0f;
    out.fog_colour[0] = uniforms[openrac::soft::kFogColour][0];
    out.fog_colour[1] = uniforms[openrac::soft::kFogColour][1];
    out.fog_colour[2] = uniforms[openrac::soft::kFogColour][2];
    out.alpha_test_compare = static_cast<int>(uniforms[openrac::soft::kAlphaTest][0]);
    out.alpha_ref = uniforms[openrac::soft::kAlphaRef][0];
    out.alpha_keep_failing = uniforms[openrac::soft::kAlphaKeepFailing][0] != 0.0f;
    out.distance_field = static_cast<int>(uniforms[openrac::soft::kDistanceField][0]);
    out.sharpen_alpha = static_cast<int>(uniforms[openrac::soft::kSharpenAlpha][0]);
    out.source_scale = static_cast<int>(uniforms[openrac::soft::kSourceScale][0]);
    out.source_fix = uniforms[openrac::soft::kSourceFix][0];
    out.blend = cap(GL_BLEND);
    out.blend_src = s.blend_src;
    out.blend_dst = s.blend_dst;
    out.blend_src_alpha = s.blend_src_alpha;
    out.blend_dst_alpha = s.blend_dst_alpha;
    out.blend_equation = s.blend_equation;
    std::copy(s.blend_colour.begin(), s.blend_colour.end(), out.blend_colour);
    std::copy(s.colour_mask.begin(), s.colour_mask.end(), out.colour_mask);
    out.depth_test = cap(GL_DEPTH_TEST);
    out.depth_func = s.depth_func;
    out.depth_mask = s.depth_mask;
    out.stencil_test = cap(GL_STENCIL_TEST);
    out.stencil_func = s.stencil_func;
    out.stencil_ref = s.stencil_ref;
    out.stencil_value_mask = s.stencil_value_mask;
    out.stencil_write_mask = s.stencil_write_mask;
    for (int face = 0; face < 2; ++face) {
        out.stencil_sfail[face] = s.stencil_ops[static_cast<std::size_t>(face)][0];
        out.stencil_dpfail[face] = s.stencil_ops[static_cast<std::size_t>(face)][1];
        out.stencil_dppass[face] = s.stencil_ops[static_cast<std::size_t>(face)][2];
    }

    // Unit 0's texture, sampled as its sampler (or itself) says.
    if (TextureObject* const texture = bound_texture(0); texture != nullptr) {
        out.texture = {texture->pixels.data(), texture->width, texture->height};
        const SamplerObject* const sampler = bound_sampler(0);
        const unsigned min_filter = sampler != nullptr ? sampler->min_filter : texture->min_filter;
        const unsigned mag_filter = sampler != nullptr ? sampler->mag_filter : texture->mag_filter;
        const unsigned wrap_s = sampler != nullptr ? sampler->wrap_s : texture->wrap_s;
        const unsigned wrap_t = sampler != nullptr ? sampler->wrap_t : texture->wrap_t;
        out.texture.linear = mag_filter == GL_LINEAR || min_filter == GL_LINEAR;
        out.texture.clamp_s = wrap_s == GL_CLAMP_TO_EDGE;
        out.texture.clamp_t = wrap_t == GL_CLAMP_TO_EDGE;
    }

    // Unit 1's texture, the distance field.
    if (TextureObject* const field = bound_texture(1); field != nullptr) {
        out.field = {field->pixels.data(), field->width, field->height};
        out.field.linear = true;
        out.field.clamp_s = true;
        out.field.clamp_t = true;
    }

    return out;
}

// Draws the primitives `indices` make, as `mode` assembles them. With no program in use nothing
// is drawn (GL draws nothing then; a program the software renderer has no implementation of
// never draws with another's shader).

// The raster time so far, in seconds.
double& raster_seconds_state() {
    static double seconds = 0.0;
    return seconds;
}

// Times one draw into the raster time.
struct RasterTimer {
    const std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();

    ~RasterTimer() {
        raster_seconds_state() +=
            std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    }
};

int count_of(const std::vector<int>& indices) {
    return static_cast<int>(indices.size());
}

void draw_indexed(unsigned mode, const std::vector<int>& indices, int instance) {
    if (std::getenv("OPENRAC_SOFT_GL_DEBUG") != nullptr) {
        static int calls = 0;
        if (calls++ < 8) {
            std::fprintf(stderr, "soft draw call %d: program %d, %d indices, mode %u\n", calls,
                         static_cast<int>(openrac::soft::active_program_kind()),
                         count_of(indices), mode);
        }
    }

    const RasterTimer timer;
    // No program, no draw.
    if (openrac::soft::active_program_kind() == openrac::soft::ProgramKind::None) {
        return;
    }

    if (std::getenv("OPENRAC_SOFT_GL_DEBUG") != nullptr) {
        // The first draw of each (program, framebuffer) pair: where the passes go.
        static std::set<std::pair<int, unsigned>> seen;
        const int kind = static_cast<int>(openrac::soft::active_program_kind());
        const unsigned fbo = state().draw_framebuffer;
        if (seen.insert({kind, fbo}).second) {
            std::fprintf(stderr, "soft draw: program %d, framebuffer %u, %d indices\n", kind, fbo,
                         count_of(indices));
        }
    }

    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);

    // GL needs a vertex array for its attributes.
    if (vao == nullptr) {
        return;
    }

    const ColourView colour = colour_view(state().draw_framebuffer);
    const DepthView depth = depth_view(state().draw_framebuffer);
    const StencilView stencil = stencil_view(state().draw_framebuffer);

    // Nothing to draw into.
    if (!colour.valid() || !depth.valid()) {
        return;
    }

    // The viewport: NDC to the target's pixels (first row on top here).
    const int vx = state().viewport[0];
    const int vy = state().viewport[1];
    const int vw = state().viewport[2] != 0 ? state().viewport[2] : colour.width;
    const int vh = state().viewport[3] != 0 ? state().viewport[3] : colour.height;
    const float half_w = static_cast<float>(vw) * 0.5f;
    const float half_h = static_cast<float>(vh) * 0.5f;

    const auto window = [&](const VsOut& v) {
        // The perspective divide, then GL's viewport transform.
        const float inv = v.w != 0.0f ? 1.0f / v.w : 0.0f;
        const float ndc_x = v.x * inv;
        const float ndc_y = v.y * inv;
        const float ndc_z = v.z * inv;
        openrac::soft::Vertex out;
        out.x = (ndc_x + 1.0f) * half_w + static_cast<float>(vx);
        // GL's window y is from the bottom; the image's rows are from the top.
        out.y =
            static_cast<float>(colour.height) - ((ndc_y + 1.0f) * half_h + static_cast<float>(vy));
        out.z = std::clamp((ndc_z + 1.0f) * 0.5f, 0.0f, 1.0f);
        out.r = v.r;
        out.g = v.g;
        out.b = v.b;
        out.a = v.a;
        out.u = v.s;
        out.v = v.t;
        out.q = v.q;
        out.w = v.w;
        out.fog = v.fog;
        out.nx = v.nx;
        out.ny = v.ny;
        out.nz = v.nz;
        out.fog_w0 = v.fog_w0;
        out.fog_w1 = v.fog_w1;
        out.lit = v.lit;
        out.glow = v.glow;
        out.colour_w = v.colour_w;
        return out;
    };

    // The scissor, in the target's pixels: GL's box has its first row at the bottom.
    int clip_x0 = 0;
    int clip_y0 = 0;
    int clip_x1 = colour.width;
    int clip_y1 = colour.height;
    if (cap(GL_SCISSOR_TEST)) {
        clip_x0 = std::clamp(state().scissor_box[0], 0, colour.width);
        clip_y0 = std::clamp(
            colour.height - (state().scissor_box[1] + state().scissor_box[3]), 0, colour.height
        );
        clip_x1 = std::clamp(state().scissor_box[0] + state().scissor_box[2], 0, colour.width);
        clip_y1 = std::clamp(colour.height - state().scissor_box[1], 0, colour.height);
    }

    // The part drawn into: the target cut to the scissor.
    if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0) {
        return;
    }

    const openrac::soft::Target target{
        colour.pixels + static_cast<std::ptrdiff_t>(clip_y0) * colour.pitch + clip_x0,
        clip_x1 - clip_x0,
        clip_y1 - clip_y0,
        colour.pitch
    };
    const openrac::soft::DepthBuffer depth_buffer{
        depth.depth + static_cast<std::ptrdiff_t>(clip_y0) * depth.width + clip_x0,
        clip_x1 - clip_x0,
        clip_y1 - clip_y0
    };
    // The stencil, when the target has one, cut to the same region.
    const openrac::soft::StencilBuffer stencil_buffer =
        stencil.valid()
        ? openrac::soft::StencilBuffer{
              stencil.stencil + static_cast<std::ptrdiff_t>(clip_y0) * stencil.width + clip_x0,
              clip_x1 - clip_x0,
              clip_y1 - clip_y0
          }
        : openrac::soft::StencilBuffer{};
    const float offset_x = static_cast<float>(clip_x0);
    const float offset_y = static_cast<float>(clip_y0);
    const openrac::soft::DrawState raster_state = draw_state();

    // Whether a triangle of this winding is a front face, and drawn.
    const bool cull = cap(GL_CULL_FACE);
    const auto drawn_face = [&](float area) {
        if (!cull) {
            return true;
        }

        // Our rows go down, GL's up: a GL counter-clockwise triangle has a negative area here.
        const bool front = state().front_face == GL_CCW ? area < 0.0f : area > 0.0f;
        const unsigned face = state().cull_face;

        if (front) {
            return face != GL_FRONT && face != GL_FRONT_AND_BACK;
        }

        return face != GL_BACK && face != GL_FRONT_AND_BACK;
    };

    // One triangle of window vertices, drawn.
    const auto raster = [&](const VsOut& a, const VsOut& b, const VsOut& c) {
        openrac::soft::Vertex v[3] = {window(a), window(b), window(c)};

        // Into the scissored target's coordinates.
        for (openrac::soft::Vertex& vertex : v) {
            vertex.x -= offset_x;
            vertex.y -= offset_y;
        }

        // The winding, as the first edge of the triangle sees it.
        const float area =
            (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        if (!drawn_face(area)) {
            return;
        }

        // The triangle's face, as GL sees it (our rows go down, GL's up): the stencil
        // operations are the face's.
        const bool front = state().front_face == GL_CCW ? area < 0.0f : area > 0.0f;
        openrac::soft::triangle(target, depth_buffer, v, raster_state, stencil_buffer, front);
    };

    // A vertex between two, `t` of the way, every field linear in clip space.
    const auto between = [](const VsOut& a, const VsOut& b, float t) {
        VsOut out;
        const auto mix = [t](float x, float y) { return x + (y - x) * t; };
        out.x = mix(a.x, b.x);
        out.y = mix(a.y, b.y);
        out.z = mix(a.z, b.z);
        out.w = mix(a.w, b.w);
        out.s = mix(a.s, b.s);
        out.t = mix(a.t, b.t);
        out.q = mix(a.q, b.q);
        out.r = mix(a.r, b.r);
        out.g = mix(a.g, b.g);
        out.b = mix(a.b, b.b);
        out.a = mix(a.a, b.a);
        out.fog = mix(a.fog, b.fog);
        out.nx = mix(a.nx, b.nx);
        out.ny = mix(a.ny, b.ny);
        out.nz = mix(a.nz, b.nz);
        out.fog_w0 = mix(a.fog_w0, b.fog_w0);
        out.fog_w1 = mix(a.fog_w1, b.fog_w1);
        out.lit = b.lit;
        out.glow = b.glow;
        out.colour_w = mix(a.colour_w, b.colour_w);
        return out;
    };

    // Draws the triangle of three indices, clipped at the near plane (w small): a vertex
    // behind the camera would otherwise project to the wrong side and cover the frame.
    const auto triangle = [&](int i0, int i1, int i2) {
        const VsOut corners[3] = {
            run_vertex_shader(*vao, i0, instance),
            run_vertex_shader(*vao, i1, instance),
            run_vertex_shader(*vao, i2, instance)
        };

        constexpr float kNearW = 1e-4f;
        VsOut polygon[4];
        int count = 0;
        for (int i = 0; i < 3; ++i) {
            const VsOut& current = corners[i];
            const VsOut& previous = corners[(i + 2) % 3];
            const bool current_in = current.w >= kNearW;
            const bool previous_in = previous.w >= kNearW;
            if (current_in != previous_in) {
                polygon[count++] =
                    between(previous, current, (kNearW - previous.w) / (current.w - previous.w));
            }
            if (current_in) {
                polygon[count++] = current;
            }
        }

        for (int i = 1; i + 1 < count; ++i) {
            raster(polygon[0], polygon[i], polygon[i + 1]);
        }
    };

    switch (mode) {
        case GL_TRIANGLES:
            for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
                triangle(indices[i], indices[i + 1], indices[i + 2]);
            }
            break;
        case GL_TRIANGLE_STRIP:
            for (std::size_t i = 0; i + 2 < indices.size(); ++i) {
                // Every other triangle turns the other way to keep the strip's faces.
                if ((i & 1) == 0) {
                    triangle(indices[i], indices[i + 1], indices[i + 2]);
                } else {
                    triangle(indices[i + 1], indices[i], indices[i + 2]);
                }
            }
            break;
        case GL_TRIANGLE_FAN:
            for (std::size_t i = 1; i + 1 < indices.size(); ++i) {
                triangle(indices[0], indices[i], indices[i + 1]);
            }
            break;
        default:
            // Points and lines cover no area: nothing yet.
            break;
    }
}

// ---- GL entry points ----

// The GL enums the world renderers use that gl.h leaves to gl_world.h.
constexpr GLenum kUniformBuffer = 0x8A11;
constexpr GLenum kTextureBuffer = 0x8C2A;

// glTexBuffer: the buffer a texture unit reads texels from (the world's record buffers).
void glTexBuffer(GLenum target, GLenum, GLuint buffer) {
    if (target == kTextureBuffer) {
        if (TextureObject* const texture = bound_texture(static_cast<unsigned>(state().active_unit))) {
            texture->buffer_texture = buffer;
        }
    }
}

// glGetUniformBlockIndex: the block's index in the program, named on first use.
GLuint glGetUniformBlockIndex(GLuint program, const GLchar* name) {
    ProgramObject* const object = object_at(program_objects(), program);
    if (object == nullptr || name == nullptr) {
        return 0xFFFFFFFFu;  // GL_INVALID_INDEX
    }

    for (std::size_t i = 0; i < object->block_names.size(); ++i) {
        if (object->block_names[i] == name) {
            return static_cast<GLuint>(i);
        }
    }

    object->block_names.emplace_back(name);
    object->block_bindings.push_back(0);
    return static_cast<GLuint>(object->block_names.size() - 1);
}

// glUniformBlockBinding: the binding point a block's data comes from.
void glUniformBlockBinding(GLuint program, GLuint index, GLuint binding) {
    ProgramObject* const object = object_at(program_objects(), program);
    if (object != nullptr && index < object->block_bindings.size()) {
        object->block_bindings[index] = binding;
    }
}

// glBindBufferBase: the buffer bound to a binding point (the world's view and lights blocks).
void glBindBufferBase(GLenum target, GLuint index, GLuint buffer) {
    if (target == kUniformBuffer && index < state().uniform_buffer_bindings.size()) {
        state().uniform_buffer_bindings[index] = buffer;
    }
}

// glGetString: what the software context is.
const GLubyte* glGetString(GLenum name) {
    static const GLubyte vendor[] = "Rac360ForXenon";
    static const GLubyte renderer[] = "OpenRAC software replay";
    static const GLubyte version[] = "4.1.0";
    static const GLubyte shading[] = "4.10";
    static const GLubyte extensions[] = "";

    switch (name) {
        case GL_VENDOR:
            return vendor;
        case GL_RENDERER:
            return renderer;
        case GL_VERSION:
            return version;
        case GL_SHADING_LANGUAGE_VERSION:
            return shading;
        case GL_EXTENSIONS:
            return extensions;
        default:
            return nullptr;
    }
}

// glGetStringi: no extensions are listed.
const GLubyte* glGetStringi(GLenum, GLuint) {
    return nullptr;
}

// glGetIntegerv: the values the port asks about.
void glGetIntegerv(GLenum pname, GLint* data) {
    if (data == nullptr) {
        return;
    }

    switch (pname) {
        case GL_MAX_TEXTURE_SIZE:
            *data = 2048;
            break;
        case GL_MAX_SAMPLES:
        case GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS:
        case GL_MAX_TEXTURE_BUFFER_SIZE:
            *data = 1;
            break;
        case GL_NUM_EXTENSIONS:
            *data = 0;
            break;
        case GL_MAJOR_VERSION:
            *data = 4;
            break;
        case GL_MINOR_VERSION:
            *data = 1;
            break;
        case GL_UNPACK_ALIGNMENT:
            *data = state().unpack_alignment;
            break;
        case GL_PACK_ALIGNMENT:
            *data = state().pack_alignment;
            break;
        case GL_VIEWPORT:
            for (int i = 0; i < 4; ++i) {
                data[i] = state().viewport[static_cast<std::size_t>(i)];
            }
            break;
        case GL_SAMPLES:
            *data = 1;
            break;
        default:
            *data = 0;
            break;
    }
}

// glGetFloatv: the values the port asks about.
void glGetFloatv(GLenum pname, GLfloat* data) {
    if (data == nullptr) {
        return;
    }

    switch (pname) {
        case GL_MAX_TEXTURE_MAX_ANISOTROPY:
            *data = 1.0f;
            break;
        default:
            *data = 0.0f;
            break;
    }
}

// glGetError: nothing goes wrong here.
GLenum glGetError() {
    return GL_NO_ERROR;
}

// glEnable.
void glEnable(GLenum cap_name) {
    state().caps.insert(cap_name);
}

// glDisable.
void glDisable(GLenum cap_name) {
    state().caps.erase(cap_name);
}

// glClear: the colour, depth and stencil of what is bound, cut to the scissor and the masks.
void glClear(GLbitfield mask) {
    const ColourView colour = colour_view(state().draw_framebuffer);
    const DepthView depth = depth_view(state().draw_framebuffer);
    const StencilView stencil = stencil_view(state().draw_framebuffer);

    // The target's size: its colour, or its depth (a shadow map) or stencil alone.
    const int area_width = colour.valid() ? colour.width
        : depth.valid()                  ? depth.width
                                         : stencil.width;
    const int area_height = colour.valid() ? colour.height
        : depth.valid()                   ? depth.height
                                          : stencil.height;

    // The region cleared: the whole target, or the scissor.
    int x0 = 0;
    int y0 = 0;
    int x1 = area_width;
    int y1 = area_height;
    if (cap(GL_SCISSOR_TEST)) {
        x0 = std::clamp(state().scissor_box[0], 0, area_width);
        y0 = std::clamp(area_height - (state().scissor_box[1] + state().scissor_box[3]), 0, area_height);
        x1 = std::clamp(state().scissor_box[0] + state().scissor_box[2], 0, area_width);
        y1 = std::clamp(area_height - state().scissor_box[1], 0, area_height);
    }

    // The depth first: clear depth is GL's window depth, the same 0..1.
    if ((mask & GL_DEPTH_BUFFER_BIT) != 0 && depth.valid()) {
        const int wide = std::min(depth.width, x1) - std::min(depth.width, x0);
        if (wide > 0) {
            for (int y = y0; y < std::min(y1, depth.height); ++y) {
                float* row = depth.depth + static_cast<std::ptrdiff_t>(y) * depth.width + x0;
                std::fill_n(row, wide, static_cast<float>(state().clear_depth));
            }
        }
    }

    // Then the stencil, as the write mask and the scissor allow.
    if ((mask & GL_STENCIL_BUFFER_BIT) != 0 && stencil.valid()) {
        const unsigned clear = static_cast<unsigned>(state().clear_stencil) & 0xFFu;
        const unsigned write = state().stencil_write_mask & 0xFFu;
        const int wide = std::min(stencil.width, x1) - std::min(stencil.width, x0);
        if (wide > 0) {
            for (int y = y0; y < std::min(y1, stencil.height); ++y) {
                std::uint8_t* const row =
                    stencil.stencil + static_cast<std::ptrdiff_t>(y) * stencil.width + x0;
                for (int x = 0; x < wide; ++x) {
                    row[x] = static_cast<std::uint8_t>((clear & write) | (row[x] & ~write));
                }
            }
        }
    }

    // Then the colour, a channel at a time as the colour mask allows.
    if ((mask & GL_COLOR_BUFFER_BIT) != 0 && colour.valid()) {
        const std::uint32_t clear = byte_of(state().clear_colour[3] * 255.0f) << 24
            | byte_of(state().clear_colour[0] * 255.0f) << 16
            | byte_of(state().clear_colour[1] * 255.0f) << 8
            | byte_of(state().clear_colour[2] * 255.0f);
        const std::uint32_t mask_word = (state().colour_mask[3] ? 0xFF000000u : 0u)
            | (state().colour_mask[0] ? 0x00FF0000u : 0u)
            | (state().colour_mask[1] ? 0x0000FF00u : 0u)
            | (state().colour_mask[2] ? 0x000000FFu : 0u);

        for (int y = y0; y < std::min(y1, colour.height); ++y) {
            std::uint32_t* row = colour.pixels + static_cast<std::ptrdiff_t>(y) * colour.pitch;
            for (int x = x0; x < std::min(x1, colour.width); ++x) {
                row[x] = (row[x] & ~mask_word) | (clear & mask_word);
            }
        }
    }
}

// glClearColor.
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    state().clear_colour = {r, g, b, a};
}

// glClearDepth.
void glClearDepth(GLdouble depth) {
    state().clear_depth = depth;
}

// glClearStencil.
void glClearStencil(GLint s) {
    state().clear_stencil = s;
}

// glViewport.
void glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    state().viewport = {x, y, width, height};
}

// glScissor: GL's corner is the lower left.
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {
    state().scissor_box = {x, y, width, height};
}

// glDepthFunc.
void glDepthFunc(GLenum func) {
    state().depth_func = func;
}

// glDepthMask.
void glDepthMask(GLboolean flag) {
    state().depth_mask = flag != 0;
}

// glStencilFunc: the test's function, reference and value mask, both faces.
void glStencilFunc(GLenum func, GLint reference, GLuint mask) {
    State& s = state();
    s.stencil_func = func;
    s.stencil_ref = std::clamp(reference, 0, 255);
    s.stencil_value_mask = mask;
}

// glStencilOpSeparate: one face's operations on test failure, depth failure and both passing.
void glStencilOpSeparate(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass) {
    std::array<std::array<unsigned, 3>, 2>& ops = state().stencil_ops;
    if (face == GL_FRONT || face == GL_FRONT_AND_BACK) {
        ops[0] = {sfail, dpfail, dppass};
    }
    if (face == GL_BACK || face == GL_FRONT_AND_BACK) {
        ops[1] = {sfail, dpfail, dppass};
    }
}

// glStencilMask: the bits of the stencil a write changes.
void glStencilMask(GLuint mask) {
    state().stencil_write_mask = mask;
}

// glColorMask.
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    state().colour_mask = {r != 0, g != 0, b != 0, a != 0};
}

// glBlendFuncSeparate.
void glBlendFuncSeparate(GLenum src_rgb, GLenum dst_rgb, GLenum src_a, GLenum dst_a) {
    state().blend_src = src_rgb;
    state().blend_dst = dst_rgb;
    state().blend_src_alpha = src_a;
    state().blend_dst_alpha = dst_a;
}

// glBlendEquation.
void glBlendEquation(GLenum mode) {
    state().blend_equation = mode;
}

// glBlendColor.
void glBlendColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    state().blend_colour = {r, g, b, a};
}

// glCullFace.
void glCullFace(GLenum mode) {
    state().cull_face = mode;
}

// glFrontFace.
void glFrontFace(GLenum mode) {
    state().front_face = mode;
}

// glPixelStorei.
void glPixelStorei(GLenum pname, GLint param) {
    if (pname == GL_UNPACK_ALIGNMENT) {
        state().unpack_alignment = param;
    } else if (pname == GL_PACK_ALIGNMENT) {
        state().pack_alignment = param;
    }
}

// glReadPixels: from the read framebuffer, GL's rows from the bottom.
void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels) {
    const ColourView colour = colour_view(state().read_framebuffer);
    const DepthView depth = depth_view(state().read_framebuffer);
    if (pixels == nullptr || !colour.valid()) {
        return;
    }

    // The depth is read as floats.
    if (format == GL_DEPTH_COMPONENT) {
        auto* out = static_cast<float*>(pixels);
        for (int j = 0; j < height; ++j) {
            const int row = colour.height - 1 - (y + j);
            for (int i = 0; i < width; ++i) {
                const int column = x + i;
                out[static_cast<std::ptrdiff_t>(j) * width + i] =
                    depth.valid() && row >= 0 && row < depth.height && column >= 0
                        && column < depth.width
                    ? depth.depth[static_cast<std::ptrdiff_t>(row) * depth.width + column]
                    : 1.0f;
            }
        }
        return;
    }

    // RGBA bytes is what the renderer asks for.
    auto* out = static_cast<std::uint8_t*>(pixels);
    const bool rgba = format == GL_RGBA && type == GL_UNSIGNED_BYTE;
    for (int j = 0; j < height; ++j) {
        const int row = colour.height - 1 - (y + j);
        for (int i = 0; i < width; ++i) {
            const int column = x + i;
            const std::uint32_t pixel = row >= 0 && row < colour.height && column >= 0
                    && column < colour.width
                ? colour.pixels[static_cast<std::ptrdiff_t>(row) * colour.pitch + column]
                : 0;
            if (rgba) {
                std::uint8_t* const at = out + (static_cast<std::ptrdiff_t>(j) * width + i) * 4;
                at[0] = static_cast<std::uint8_t>((pixel >> 16) & 0xFF);
                at[1] = static_cast<std::uint8_t>((pixel >> 8) & 0xFF);
                at[2] = static_cast<std::uint8_t>(pixel & 0xFF);
                at[3] = static_cast<std::uint8_t>(pixel >> 24);
            } else {
                std::memcpy(out + (static_cast<std::ptrdiff_t>(j) * width + i) * 4, &pixel, 4);
            }
        }
    }
}

// glCopyTexSubImage2D: the read framebuffer's rows into the bound texture's, GL's order.
void glCopyTexSubImage2D(
    GLenum, GLint, GLint xoff, GLint yoff, GLint x, GLint y, GLsizei width, GLsizei height
) {
    const ColourView source = colour_view(state().read_framebuffer);
    TextureObject* const texture = bound_texture(static_cast<unsigned>(state().active_unit));

    if (!source.valid() || texture == nullptr || texture->is_depth || texture->width == 0) {
        return;
    }

    for (int j = 0; j < height; ++j) {
        // GL's row y + j counts from the bottom; the image's from the top.
        const int source_row = source.height - 1 - (y + j);
        const int destination_row = yoff + j;
        if (source_row < 0 || source_row >= source.height || destination_row < 0
            || destination_row >= texture->height) {
            continue;
        }

        for (int i = 0; i < width; ++i) {
            const int source_column = x + i;
            const int destination_column = xoff + i;
            if (source_column < 0 || source_column >= source.width || destination_column < 0
                || destination_column >= texture->width) {
                continue;
            }

            texture->pixels[static_cast<std::size_t>(destination_row) * texture->width
                            + destination_column] =
                source.pixels[static_cast<std::ptrdiff_t>(source_row) * source.pitch + source_column];
        }
    }
}

// glFinish: the software draws are done when they return.
void glFinish() {}

// glGenTextures.
void glGenTextures(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(textures());
    }
}

// glDeleteTextures.
void glDeleteTextures(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (TextureObject* const texture = object_at(textures(), names[i])) {
            *texture = TextureObject{};
        }
    }
}

// glBindTexture: the active unit's 2D texture.
void glBindTexture(GLenum, GLuint texture) {
    const int unit = std::clamp(state().active_unit, 0, 7);
    state().bound_textures[static_cast<std::size_t>(unit)] = texture;
}

// glActiveTexture.
void glActiveTexture(GLenum texture) {
    state().active_unit = static_cast<int>(texture) - static_cast<int>(GL_TEXTURE0);
}

// glTexImage2D: the bound texture's storage and first upload.
void glTexImage2D(
    GLenum,
    GLint,
    GLint internal_format,
    GLsizei width,
    GLsizei height,
    GLint,
    GLenum format,
    GLenum type,
    const void* pixels
) {
    TextureObject* const texture = bound_texture(static_cast<unsigned>(state().active_unit));

    // A texture never bound takes nothing.
    if (texture == nullptr) {
        return;
    }

    texture->width = width;
    texture->height = height;
    texture->is_depth = depth_format(internal_format);
    if (texture->is_depth) {
        const std::size_t size =
            static_cast<std::size_t>(std::max(width, 0)) * std::max(height, 0) + 8;
        texture->depths.assign(size, 1.0f);
        // A combined depth-stencil texture keeps its stencil image too.
        if (stencil_format(internal_format)) {
            texture->stencils.assign(size, 0);
        } else {
            texture->stencils.clear();
        }
        texture->pixels.clear();
        // Depth uploads are not read by the 2D path; the storage is what a framebuffer attaches.
        (void)format;
        (void)type;
        (void)pixels;
    } else if (format == GL_RGBA && type == GL_FLOAT) {
        // The joint palette and other float images: four floats a texel, kept as uploaded.
        texture->floats.assign(
            static_cast<std::size_t>(std::max(width, 0)) * std::max(height, 0) * 4, 0.0f
        );
        if (pixels != nullptr) {
            std::memcpy(texture->floats.data(), pixels, texture->floats.size() * sizeof(float));
        }
        texture->pixels.clear();
        texture->depths.clear();
    } else {
        texture->pixels = upload_pixels(width, height, format, type, pixels);
        texture->floats.clear();
        texture->depths.clear();
    }
}

// glCompressedTexImage2D: a compressed picture is stored empty (the 2D path uploads RGBA8).
void glCompressedTexImage2D(GLenum, GLint, GLenum, GLsizei width, GLsizei height, GLint, GLsizei, const void*) {
    TextureObject* const texture = bound_texture(static_cast<unsigned>(state().active_unit));

    if (texture == nullptr) {
        return;
    }

    texture->width = width;
    texture->height = height;
    texture->is_depth = false;
    texture->pixels.assign(static_cast<std::size_t>(std::max(width, 0)) * std::max(height, 0) + 8, 0);
    texture->depths.clear();
}

// glCompressedTexSubImage2D: ignored, as the compressed picture is stored empty.
void glCompressedTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLsizei, const void*) {}

// glTexSubImage2D: a rectangle of the bound texture.
void glTexSubImage2D(
    GLenum,
    GLint,
    GLint xoff,
    GLint yoff,
    GLsizei width,
    GLsizei height,
    GLenum format,
    GLenum type,
    const void* pixels
) {
    TextureObject* const texture = bound_texture(static_cast<unsigned>(state().active_unit));

    // A texture never given storage takes nothing.
    if (texture == nullptr || texture->is_depth || texture->width == 0) {
        return;
    }

    // A float image is updated texel by texel in its own storage.
    if (format == GL_RGBA && type == GL_FLOAT && !texture->floats.empty()) {
        const auto* const source = static_cast<const float*>(pixels);
        for (int y = 0; y < height; ++y) {
            const int row = yoff + y;
            if (row < 0 || row >= texture->height || source == nullptr) {
                continue;
            }
            for (int x = 0; x < width; ++x) {
                const int column = xoff + x;
                if (column < 0 || column >= texture->width) {
                    continue;
                }
                for (int i = 0; i < 4; ++i) {
                    texture->floats[(static_cast<std::size_t>(row) * texture->width + column) * 4
                                    + i] =
                        source[(static_cast<std::size_t>(y) * width + x) * 4 + i];
                }
            }
        }
        return;
    }

    const std::vector<std::uint32_t> uploaded = upload_pixels(width, height, format, type, pixels);
    for (int y = 0; y < height; ++y) {
        const int row = yoff + y;
        if (row < 0 || row >= texture->height) {
            continue;
        }

        for (int x = 0; x < width; ++x) {
            const int column = xoff + x;
            if (column < 0 || column >= texture->width) {
                continue;
            }

            texture->pixels[static_cast<std::size_t>(row) * texture->width + column] =
                uploaded[static_cast<std::size_t>(y) * width + x];
        }
    }
}

// glTexParameteri.
void glTexParameteri(GLenum, GLenum pname, GLint param) {
    TextureObject* const texture = bound_texture(static_cast<unsigned>(state().active_unit));
    if (texture == nullptr) {
        return;
    }

    switch (pname) {
        case GL_TEXTURE_MIN_FILTER:
            texture->min_filter = static_cast<unsigned>(param);
            break;
        case GL_TEXTURE_MAG_FILTER:
            texture->mag_filter = static_cast<unsigned>(param);
            break;
        case GL_TEXTURE_WRAP_S:
            texture->wrap_s = static_cast<unsigned>(param);
            break;
        case GL_TEXTURE_WRAP_T:
            texture->wrap_t = static_cast<unsigned>(param);
            break;
        default:
            break;
    }
}

// glTexParameterf.
void glTexParameterf(GLenum target, GLenum pname, GLfloat param) {
    glTexParameteri(target, pname, static_cast<GLint>(param));
}

// glGenerateMipmap: one level only.
void glGenerateMipmap(GLenum) {}

// glGenSamplers.
void glGenSamplers(GLsizei count, GLuint* names) {
    for (GLsizei i = 0; i < count; ++i) {
        names[i] = make_name(samplers());
    }
}

// glDeleteSamplers.
void glDeleteSamplers(GLsizei count, const GLuint* names) {
    for (GLsizei i = 0; i < count; ++i) {
        if (SamplerObject* const sampler = object_at(samplers(), names[i])) {
            *sampler = SamplerObject{};
        }
    }
}

// glBindSampler.
void glBindSampler(GLuint unit, GLuint sampler) {
    if (unit < 8) {
        state().bound_samplers[unit] = sampler;
    }
}

// glSamplerParameteri.
void glSamplerParameteri(GLuint sampler_name, GLenum pname, GLint param) {
    SamplerObject* const sampler = object_at(samplers(), sampler_name);
    if (sampler == nullptr) {
        return;
    }

    switch (pname) {
        case GL_TEXTURE_MIN_FILTER:
            sampler->min_filter = static_cast<unsigned>(param);
            break;
        case GL_TEXTURE_MAG_FILTER:
            sampler->mag_filter = static_cast<unsigned>(param);
            break;
        case GL_TEXTURE_WRAP_S:
            sampler->wrap_s = static_cast<unsigned>(param);
            break;
        case GL_TEXTURE_WRAP_T:
            sampler->wrap_t = static_cast<unsigned>(param);
            break;
        default:
            break;
    }
}

// glGenBuffers.
void glGenBuffers(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(buffers());
    }
}

// glDeleteBuffers.
void glDeleteBuffers(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (BufferObject* const buffer = object_at(buffers(), names[i])) {
            *buffer = BufferObject{};
        }
    }
}

// glBindBuffer: the array buffer, or the current vertex array's element buffer.
void glBindBuffer(GLenum target, GLuint buffer) {
    if (target == GL_ARRAY_BUFFER) {
        state().bound_array_buffer = buffer;
    } else if (VertexArrayObject* const vao =
                   object_at(vertex_arrays(), state().current_vertex_array)) {
        vao->element_buffer = buffer;
    }
}

// The buffer `target` names, or null.
BufferObject* target_buffer(GLenum target) {
    const unsigned name = target == GL_ARRAY_BUFFER
        ? state().bound_array_buffer
        : object_at(vertex_arrays(), state().current_vertex_array)
            ? object_at(vertex_arrays(), state().current_vertex_array)->element_buffer
            : 0;
    return object_at(buffers(), name);
}

// glBufferData.
void glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
    BufferObject* const buffer = target_buffer(target);
    if (buffer == nullptr) {
        return;
    }

    buffer->target = target;
    buffer->data.resize(static_cast<std::size_t>(std::max<std::ptrdiff_t>(size, 0)));
    if (data != nullptr) {
        std::memcpy(buffer->data.data(), data, buffer->data.size());
    }

    (void)usage;
}

// glBufferSubData.
void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) {
    BufferObject* const buffer = target_buffer(target);
    if (buffer == nullptr || data == nullptr || offset < 0) {
        return;
    }

    const std::size_t at = static_cast<std::size_t>(offset);
    const std::size_t count = static_cast<std::size_t>(std::max<std::ptrdiff_t>(size, 0));
    if (at + count > buffer->data.size()) {
        return;
    }

    std::memcpy(buffer->data.data() + at, data, count);
}

// glGenVertexArrays.
void glGenVertexArrays(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(vertex_arrays());
    }
}

// glDeleteVertexArrays.
void glDeleteVertexArrays(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (VertexArrayObject* const vao = object_at(vertex_arrays(), names[i])) {
            *vao = VertexArrayObject{};
        }
    }
}

// glBindVertexArray.
void glBindVertexArray(GLuint array) {
    state().current_vertex_array = array;
}

// glEnableVertexAttribArray.
void glEnableVertexAttribArray(GLuint index) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < vao->attributes.size()) {
        vao->attributes[index].enabled = true;
    }
}

// glVertexAttribPointer.
void glVertexAttribPointer(
    GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer
) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao == nullptr || index >= vao->attributes.size()) {
        return;
    }

    AttribPointer& attribute = vao->attributes[index];
    attribute.enabled = true;
    attribute.buffer = state().bound_array_buffer;
    attribute.size = size;
    attribute.type = type;
    attribute.normalized = normalized != 0;
    attribute.stride = stride;
    attribute.offset = reinterpret_cast<std::ptrdiff_t>(pointer);
    attribute.integer = false;
}

// glVertexAttribIPointer.
void glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const void* pointer) {
    glVertexAttribPointer(index, size, type, GL_FALSE, stride, pointer);
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < vao->attributes.size()) {
        vao->attributes[index].integer = true;
    }
}

// glVertexAttribDivisor.
void glVertexAttribDivisor(GLuint index, GLuint divisor) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < vao->attributes.size()) {
        vao->attributes[index].divisor = divisor;
    }
}

// glDrawArrays.
// The arrays draw of one instance.
void draw_arrays(GLenum mode, GLint first, GLsizei count, int instance) {
    std::vector<int> indices(static_cast<std::size_t>(std::max(count, 0)));
    for (GLsizei i = 0; i < count; ++i) {
        indices[static_cast<std::size_t>(i)] = first + i;
    }

    draw_indexed(mode, indices, instance);
}

void glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    draw_arrays(mode, first, count, 0);
}

// glDrawArraysInstanced: each instance drawn in turn, its per-instance attributes from its own
// record (read_attribute's divisor rule).
void glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instances) {
    for (GLsizei instance = 0; instance < std::max(instances, 1); ++instance) {
        draw_arrays(mode, first, count, instance);
    }
}

// glDrawElements.
void draw_elements(GLenum mode, GLsizei count, GLenum type, const void* indices, int instance) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    BufferObject* const buffer = vao != nullptr ? object_at(buffers(), vao->element_buffer) : nullptr;

    // With an element buffer bound, `indices` is a byte offset into it (GL's rule); without
    // one it is client memory.
    const std::size_t offset_bytes =
        buffer != nullptr ? static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(indices)) : 0;
    const std::uint8_t* data = buffer != nullptr
        ? buffer->data.data() + std::min(offset_bytes, buffer->data.size())
        : static_cast<const std::uint8_t*>(indices);
    const std::size_t available = buffer != nullptr
        ? buffer->data.size() - std::min(offset_bytes, buffer->data.size())
        : static_cast<std::size_t>(count) * 4;

    std::vector<int> values;
    values.reserve(static_cast<std::size_t>(std::max(count, 0)));
    for (GLsizei i = 0; i < count; ++i) {
        const std::size_t at = static_cast<std::size_t>(i) * (type == GL_UNSIGNED_SHORT ? 2 : type == GL_UNSIGNED_INT ? 4 : 1);
        if (data == nullptr || at >= available) {
            break;
        }

        if (type == GL_UNSIGNED_SHORT) {
            std::uint16_t value = 0;
            std::memcpy(&value, data + at, 2);
            values.push_back(value);
        } else if (type == GL_UNSIGNED_INT) {
            std::uint32_t value = 0;
            std::memcpy(&value, data + at, 4);
            values.push_back(static_cast<int>(value));
        } else {
            values.push_back(data[at]);
        }
    }

    draw_indexed(mode, values, instance);
}

void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    draw_elements(mode, count, type, indices, 0);
}

// glDrawElementsInstanced: each instance drawn in turn, its per-instance attributes from its own
// record.
void glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instances) {
    for (GLsizei instance = 0; instance < std::max(instances, 1); ++instance) {
        draw_elements(mode, count, type, indices, instance);
    }
}

// ---- shader and program objects ----

// glCreateShader.
GLuint glCreateShader(GLenum type) {
    const unsigned name = make_name(shader_objects());
    shader_objects()[name].type = type;
    return name;
}

// glShaderSource: the strings joined.
void glShaderSource(GLuint shader, GLsizei count, const GLchar* const* strings, const GLint* lengths) {
    ShaderObject* const object = object_at(shader_objects(), shader);

    // An object deleted or never made takes nothing.
    if (object == nullptr) {
        return;
    }

    object->source.clear();
    for (GLsizei i = 0; i < count; ++i) {
        const char* const text = strings[i];

        // A null string is nothing.
        if (text == nullptr) {
            continue;
        }

        // A negative length means the string runs to its terminator.
        if (lengths != nullptr && lengths[i] >= 0) {
            object->source.append(text, static_cast<std::size_t>(lengths[i]));
        } else {
            object->source.append(text);
        }
    }
}

// glCompileShader: the text is kept; nothing compiles.
void glCompileShader(GLuint) {}

// glGetShaderiv: a shader always compiles here.
void glGetShaderiv(GLuint, GLenum pname, GLint* params) {
    if (params != nullptr) {
        *params = pname == GL_COMPILE_STATUS ? 1 : 0;
    }
}

// glGetShaderInfoLog: the empty log.
void glGetShaderInfoLog(GLuint, GLsizei size, GLsizei* length, GLchar* log) {
    if (length != nullptr) {
        *length = 0;
    }

    if (log != nullptr && size > 0) {
        log[0] = '\0';
    }
}

// glDeleteShader.
void glDeleteShader(GLuint shader) {
    if (ShaderObject* const object = object_at(shader_objects(), shader)) {
        *object = ShaderObject{};
    }
}

// glCreateProgram.
GLuint glCreateProgram() {
    return make_name(program_objects());
}

// glAttachShader.
void glAttachShader(GLuint program, GLuint shader) {
    if (ProgramObject* const object = object_at(program_objects(), program)) {
        object->shaders.push_back(shader);
    }
}

// glBindAttribLocation: the direct shader's attributes are its layout locations.
void glBindAttribLocation(GLuint, GLuint, const GLchar*) {}

// True when `text` has `needle`.
bool has(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

// glLinkProgram: the program's kind is read from its stages' text.
void glLinkProgram(GLuint program) {
    ProgramObject* const object = object_at(program_objects(), program);

    // A program deleted or never made links nothing.
    if (object == nullptr) {
        return;
    }

    std::string vertex;
    std::string fragment;

    for (const unsigned shader : object->shaders) {
        const ShaderObject* const stage = object_at(shader_objects(), shader);

        // Each stage of the direct pair is kept by its type.
        if (stage == nullptr) {
            continue;
        }

        if (stage->type == GL_VERTEX_SHADER) {
            vertex = stage->source;
        } else if (stage->type == GL_FRAGMENT_SHADER) {
            fragment = stage->source;
        }
    }

    // The programs the software renderer draws with, recognised by their source: the direct
    // pair of the replay, and the scene's sky shells (viewer/shaders/sky.vert + sky.frag).
    if (has(vertex, "pixel_offset") && has(vertex, "v_stq") && has(fragment, "alpha_keep_failing")) {
        object->kind = has(fragment, "#define OPENRAC_SAMPLE_MASK")
                           ? openrac::soft::ProgramKind::DirectMasked
                           : openrac::soft::ProgramKind::Direct;
    } else if (has(vertex, "uniform mat4 shell") && has(vertex, "v_uv")
               && has(fragment, "sky_tint")) {
        object->kind = openrac::soft::ProgramKind::Sky;
    } else if (has(vertex, "#define OPENRAC_STATIC_COLOUR 1")
               && has(fragment, "#define OPENRAC_COLOUR_SPECIALISED 1")
               && has(vertex, "v_fog_w")) {
        // The scene mesh's static colour variants only (not the full mesh, which has more
        // passes): the fragment's solid define says which.
        object->kind = has(fragment, "#define OPENRAC_SOLID 1")
                           ? openrac::soft::ProgramKind::MeshSolid
                           : has(fragment, "const int translucent_pass = 1;")
                                 ? openrac::soft::ProgramKind::MeshTranslucent
                                 : openrac::soft::ProgramKind::MeshAlpha;
    } else if (has(vertex, "#define OPENRAC_COLOUR_SPECIALISED 1")
               && has(fragment, "#define OPENRAC_COLOUR_SPECIALISED 1")
               && !has(fragment, "#define OPENRAC_STATIC_COLOUR 1")
               && !has(fragment, "#define OPENRAC_EARLY_LIGHTING 1") && has(vertex, "v_fog_w")) {
        // A live moby's colour program (skinned by the joint palette and lit by the light
        // sets), the opaque pass: the fragment's pass controls are constants 0.
        object->kind = openrac::soft::ProgramKind::MeshMoby;
    } else if (has(vertex, "v_fog_w") && has(fragment, "out_colour")
               && !has(vertex, "#define OPENRAC_COLOUR_SPECIALISED 1")
               && !has(fragment, "#define OPENRAC_EARLY_LIGHTING 1")
               && !has(fragment, "#define OPENRAC_ENHANCED_RENDERING 1")) {
        // The full mesh: every pass, the metal path and the mod materials; the subset the
        // software renderer draws is its own (soft_raster.cpp, program 6).
        object->kind = openrac::soft::ProgramKind::Mesh;
    } else if (has(vertex, "moby_light") && !has(vertex, "#define OPENRAC_DEPTH_NORMALS 1")
               && has(fragment, "#define OPENRAC_DEPTH_SOLID 1")) {
        // The depth prepass, solid: position and depth only (the surface-normal variant, which
        // is compiled with OPENRAC_DEPTH_NORMALS, is another program).
        object->kind = openrac::soft::ProgramKind::MeshDepthSolid;
    } else if (has(vertex, "moby_light") && has(fragment, "v_glow")
               && !has(vertex, "#define OPENRAC_DEPTH_NORMALS 1")
               && !has(fragment, "out_colour")) {
        // The depth prepass with the texture's alpha discards.
        object->kind = openrac::soft::ProgramKind::MeshDepth;
    } else if (has(vertex, "v_colour_w") && has(vertex, "v_stq")
               && has(fragment, "alpha_keep_failing")
               && !has(vertex, "#define OPENRAC_EFFECT_PAIR 1")
               && !has(vertex, "#define OPENRAC_EFFECT_POSITION 1")
               && !has(fragment, "#define OPENRAC_EFFECT_FIXED 1")
               && !has(fragment, "#define OPENRAC_EFFECT_MATERIAL 1")) {
        // The effect renderer's plain draws: effect.vert and the direct fragment.
        object->kind = openrac::soft::ProgramKind::Effect;
    } else if (has(vertex, "gl_VertexID") && has(fragment, "frag_colour")
               && !has(fragment, "v_")) {
        // The shadow composite: a full-screen triangle darkening what the stencil marked (its
        // fragment is the shadow's alone: no varyings).
        object->kind = openrac::soft::ProgramKind::ShadowComposite;
    } else if (has(vertex, "max(gl_Position.z") && has(fragment, "frag_colour")
               && !has(fragment, "v_")) {
        // The shadow volumes: the casters' surfaces counted in the stencil.
        object->kind = openrac::soft::ProgramKind::ShadowVolume;
    } else {
        object->kind = openrac::soft::ProgramKind::None;
    }
}

// glGetProgramiv: a program links; its log length is empty.
void glGetProgramiv(GLuint, GLenum pname, GLint* params) {
    if (params != nullptr) {
        *params = pname == GL_LINK_STATUS ? 1 : 0;
    }
}

// glGetProgramInfoLog: the empty log.
void glGetProgramInfoLog(GLuint, GLsizei size, GLsizei* length, GLchar* log) {
    if (length != nullptr) {
        *length = 0;
    }

    if (log != nullptr && size > 0) {
        log[0] = '\0';
    }
}

// glDeleteProgram.
void glDeleteProgram(GLuint program) {
    if (ProgramObject* const object = object_at(program_objects(), program)) {
        *object = ProgramObject{};
    }

    // Deleting the program in use leaves none.
    if (state().bound_program == program) {
        state().bound_program = 0;
    }
}

// glUseProgram.
void glUseProgram(GLuint program) {
    state().bound_program = object_at(program_objects(), program) != nullptr ? program : 0;
}

// glGetUniformLocation: the direct shader's uniforms by name, and for the world's programs a
// named slot (matrices, vectors, arrays) the glUniform* writers fill.
GLint glGetUniformLocation(GLuint program, const GLchar* name) {
    ProgramObject* const object = object_at(program_objects(), program);

    if (object == nullptr || object->kind == openrac::soft::ProgramKind::None || name == nullptr) {
        return -1;
    }

    if (object->kind != openrac::soft::ProgramKind::Direct
        && object->kind != openrac::soft::ProgramKind::DirectMasked) {
        for (std::size_t i = 0; i < object->named_uniforms.size(); ++i) {
            if (object->named_uniforms[i].name == name) {
                return openrac::soft::kNamedUniformBase + static_cast<GLint>(i);
            }
        }

        object->named_uniforms.push_back({name, {}});
        return openrac::soft::kNamedUniformBase
            + static_cast<GLint>(object->named_uniforms.size() - 1);
    }

    return openrac::soft::uniform_id_for_name(name);
}

// The named uniform `location` addresses, or null (a direct program's slot is not one).
std::vector<float>* named_uniform_slot(GLint location) {
    ProgramObject* const program = current_program_object();
    if (program == nullptr || location < openrac::soft::kNamedUniformBase) {
        return nullptr;
    }

    const std::size_t index = static_cast<std::size_t>(location - openrac::soft::kNamedUniformBase);
    if (index >= program->named_uniforms.size()) {
        return nullptr;
    }

    return &program->named_uniforms[index].values;
}

// Writes `count` floats of a named uniform.
bool write_named_uniform(GLint location, const float* values, std::size_t count) {
    std::vector<float>* const slot = named_uniform_slot(location);
    if (slot == nullptr) {
        return false;
    }

    slot->assign(values, values + count);
    return true;
}

// glUniform1i.
void glUniform1i(GLint location, GLint v0) {
    const float value = static_cast<float>(v0);
    if (write_named_uniform(location, &value, 1)) {
        return;
    }
    if (float* const slot = uniform_slot(location, 1)) {
        slot[0] = value;
    }
}

// glUniform1ui.
void glUniform1ui(GLint location, GLuint v0) {
    const float value = static_cast<float>(v0);
    if (write_named_uniform(location, &value, 1)) {
        return;
    }
    if (float* const slot = uniform_slot(location, 1)) {
        slot[0] = value;
    }
}

// glUniform1f.
void glUniform1f(GLint location, GLfloat v0) {
    if (write_named_uniform(location, &v0, 1)) {
        return;
    }
    if (float* const slot = uniform_slot(location, 1)) {
        slot[0] = v0;
    }
}

// glUniform2f.
void glUniform2f(GLint location, GLfloat v0, GLfloat v1) {
    const float values[2] = {v0, v1};
    if (write_named_uniform(location, values, 2)) {
        return;
    }
    if (float* const slot = uniform_slot(location, 2)) {
        slot[0] = v0;
        slot[1] = v1;
    }
}

// glUniform3f.
void glUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {
    const float values[3] = {v0, v1, v2};
    if (write_named_uniform(location, values, 3)) {
        return;
    }
    if (float* const slot = uniform_slot(location, 3)) {
        slot[0] = v0;
        slot[1] = v1;
        slot[2] = v2;
    }
}

// glUniform4f.
void glUniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) {
    const float values[4] = {v0, v1, v2, v3};
    if (write_named_uniform(location, values, 4)) {
        return;
    }
    if (float* const slot = uniform_slot(location, 4)) {
        slot[0] = v0;
        slot[1] = v1;
        slot[2] = v2;
        slot[3] = v3;
    }
}

// glUniform4fv: an array's vectors for the world's programs, the first vector for the direct one.
void glUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    if (value == nullptr) {
        return;
    }

    if (write_named_uniform(location, value, static_cast<std::size_t>(std::max(count, 0)) * 4)) {
        return;
    }

    glUniform4f(location, value[0], value[1], value[2], value[3]);
}

// glUniformMatrix4fv: the world's matrices, column-major as GL keeps them (the direct shader has
// no matrix).
void glUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value) {
    if (value == nullptr || transpose != 0) {
        return;
    }

    std::array<float, 16> matrix{};
    for (int i = 0; i < 16; ++i) {
        matrix[static_cast<std::size_t>(i)] = value[i];
    }
    (void)count;
    (void)write_named_uniform(location, matrix.data(), matrix.size());
}

// ---- framebuffer objects ----

// glGenFramebuffers.
void glGenFramebuffers(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(framebuffers());
    }
}

// glDeleteFramebuffers.
void glDeleteFramebuffers(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (FramebufferObject* const fbo = object_at(framebuffers(), names[i])) {
            *fbo = FramebufferObject{};
        }
    }
}

// glBindFramebuffer: both, or the one the target names.
void glBindFramebuffer(GLenum target, GLuint framebuffer) {
    if (target == GL_FRAMEBUFFER) {
        state().draw_framebuffer = framebuffer;
        state().read_framebuffer = framebuffer;
    } else if (target == GL_DRAW_FRAMEBUFFER) {
        state().draw_framebuffer = framebuffer;
    } else if (target == GL_READ_FRAMEBUFFER) {
        state().read_framebuffer = framebuffer;
    }
}

// glFramebufferTexture2D: the colour or depth texture of the framebuffer bound.
void glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum, GLuint texture, GLint) {
    const unsigned name =
        target == GL_READ_FRAMEBUFFER ? state().read_framebuffer : state().draw_framebuffer;
    FramebufferObject* const fbo = object_at(framebuffers(), name);

    if (fbo == nullptr) {
        return;
    }

    if (attachment == GL_COLOR_ATTACHMENT0) {
        fbo->colour_texture = texture;
        fbo->colour_renderbuffer = 0;
    } else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT) {
        fbo->depth_texture = texture;
        fbo->depth_renderbuffer = 0;
    }
}

// glFramebufferRenderbuffer.
void glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum, GLuint renderbuffer) {
    const unsigned name =
        target == GL_READ_FRAMEBUFFER ? state().read_framebuffer : state().draw_framebuffer;
    FramebufferObject* const fbo = object_at(framebuffers(), name);

    if (fbo == nullptr) {
        return;
    }

    if (attachment == GL_COLOR_ATTACHMENT0) {
        fbo->colour_renderbuffer = renderbuffer;
        fbo->colour_texture = 0;
    } else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT) {
        fbo->depth_renderbuffer = renderbuffer;
        fbo->depth_texture = 0;
    }
}

// glCheckFramebufferStatus: the software targets are always complete.
GLenum glCheckFramebufferStatus(GLenum) {
    return GL_FRAMEBUFFER_COMPLETE;
}

// glGenRenderbuffers.
void glGenRenderbuffers(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(renderbuffers());
    }
}

// glDeleteRenderbuffers.
void glDeleteRenderbuffers(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (RenderbufferObject* const rb = object_at(renderbuffers(), names[i])) {
            *rb = RenderbufferObject{};
        }
    }
}

// glBindRenderbuffer.
void glBindRenderbuffer(GLenum, GLuint renderbuffer) {
    state().bound_renderbuffer = renderbuffer;
}

// glRenderbufferStorage: colour, depth or stencil storage of the bound renderbuffer.
void glRenderbufferStorage(GLenum, GLenum format, GLsizei width, GLsizei height) {
    RenderbufferObject* const rb = object_at(renderbuffers(), state().bound_renderbuffer);
    if (rb == nullptr) {
        return;
    }

    rb->width = width;
    rb->height = height;
    rb->is_depth = depth_format(static_cast<int>(format))
        || format == GL_DEPTH_STENCIL || format == GL_STENCIL_ATTACHMENT;
    const std::size_t size =
        static_cast<std::size_t>(std::max(width, 0)) * std::max(height, 0) + 8;

    // A combined depth-stencil keeps both images, a stencil one only its own.
    if (stencil_format(static_cast<int>(format))) {
        rb->stencils.assign(size, 0);
    } else {
        rb->stencils.clear();
    }

    if (rb->is_depth) {
        rb->depths.assign(size, 1.0f);
        rb->pixels.clear();
    } else {
        rb->pixels.assign(size, 0);
        rb->depths.clear();
    }
}

// glRenderbufferStorageMultisample: one sample a pixel here.
void glRenderbufferStorageMultisample(GLenum target, GLsizei, GLenum format, GLsizei width, GLsizei height) {
    glRenderbufferStorage(target, format, width, height);
}

// glBlitFramebuffer: the source read framebuffer's rectangle into the destination's, nearest.
// The window picture the frontend blits into the default framebuffer, written as a PPM when
// OPENRAC_SOFT_GL_DUMP names a prefix (the M11 harness: compare with the OpenGL frame).
void dump_window_picture(const ColourView& picture) {
    static const char* const prefix = std::getenv("OPENRAC_SOFT_GL_DUMP");
    static int presents = 0;
    // Every thirtieth picture, keeping the disk bounded: a run's late frames (the world) are
    // sampled too, not only the first ones.
    const int present = presents++;
    if (prefix == nullptr || !picture.valid() || present % 30 != 0 || present / 30 >= 24) {
        return;
    }

    char path[512];
    std::snprintf(path, sizeof(path), "%s-%04d.ppm", prefix, present);
    std::FILE* const file = std::fopen(path, "wb");
    if (file == nullptr) {
        return;
    }

    std::fprintf(file, "P6\n%d %d\n255\n", picture.width, picture.height);
    for (int y = 0; y < picture.height; ++y) {
        for (int x = 0; x < picture.width; ++x) {
            const std::uint32_t pixel =
                picture.pixels[static_cast<std::ptrdiff_t>(y) * picture.pitch + x];
            const std::uint8_t rgb[3] = {
                static_cast<std::uint8_t>((pixel >> 16) & 0xFF),
                static_cast<std::uint8_t>((pixel >> 8) & 0xFF),
                static_cast<std::uint8_t>(pixel & 0xFF)};
            std::fwrite(rgb, 1, sizeof(rgb), file);
        }
    }
    std::fclose(file);
}

void glBlitFramebuffer(
    GLint sx0,
    GLint sy0,
    GLint sx1,
    GLint sy1,
    GLint dx0,
    GLint dy0,
    GLint dx1,
    GLint dy1,
    GLbitfield mask,
    GLenum
) {
    const ColourView source = colour_view(state().read_framebuffer);
    const ColourView destination = colour_view(state().draw_framebuffer);
    const DepthView source_depth = depth_view(state().read_framebuffer);
    const DepthView destination_depth = depth_view(state().draw_framebuffer);

    // A rectangle of no size is nothing.
    if (sx1 <= sx0 || sy1 <= sy0 || dx1 <= dx0 || dy1 <= dy0) {
        return;
    }

    // The colour, each destination pixel from its place in the source (both GL's rows from the
    // bottom).
    if ((mask & GL_COLOR_BUFFER_BIT) != 0 && source.valid() && destination.valid()) {
        for (int y = 0; y < dy1 - dy0; ++y) {
            const int target_row = destination.height - 1 - (dy0 + y);
            const int source_y = sy0 + (y * (sy1 - sy0)) / (dy1 - dy0);
            const int source_row = source.height - 1 - source_y;
            if (target_row < 0 || target_row >= destination.height || source_row < 0
                || source_row >= source.height) {
                continue;
            }

            for (int x = 0; x < dx1 - dx0; ++x) {
                const int target_column = dx0 + x;
                const int source_x = sx0 + (x * (sx1 - sx0)) / (dx1 - dx0);
                if (target_column < 0 || target_column >= destination.width || source_x < 0
                    || source_x >= source.width) {
                    continue;
                }

                destination.pixels[static_cast<std::ptrdiff_t>(target_row) * destination.pitch
                                   + target_column] =
                    source.pixels[static_cast<std::ptrdiff_t>(source_row) * source.pitch + source_x];
            }
        }

        if (state().draw_framebuffer == 0) {
            dump_window_picture(destination);
        }
    }

    // The depth, the same way.
    if ((mask & GL_DEPTH_BUFFER_BIT) != 0 && source_depth.valid() && destination_depth.valid()) {
        for (int y = 0; y < dy1 - dy0; ++y) {
            const int target_row = destination_depth.height - 1 - (dy0 + y);
            const int source_y = sy0 + (y * (sy1 - sy0)) / (dy1 - dy0);
            const int source_row = source_depth.height - 1 - source_y;
            if (target_row < 0 || target_row >= destination_depth.height || source_row < 0
                || source_row >= source_depth.height) {
                continue;
            }

            for (int x = 0; x < dx1 - dx0; ++x) {
                const int target_column = dx0 + x;
                const int source_x = sx0 + (x * (sx1 - sx0)) / (dx1 - dx0);
                if (target_column < 0 || target_column >= destination_depth.width || source_x < 0
                    || source_x >= source_depth.width) {
                    continue;
                }

                destination_depth.depth[static_cast<std::ptrdiff_t>(target_row)
                                            * destination_depth.width + target_column] =
                    source_depth.depth[static_cast<std::ptrdiff_t>(source_row) * source_depth.width
                                       + source_x];
            }
        }
    }
}

// ---- the optional desktop and extension entries ----

// glPolygonMode: everything is filled.
void glPolygonMode(GLenum, GLenum) {}

// glInvalidateFramebuffer: nothing to invalidate.
void glInvalidateFramebuffer(GLenum, GLsizei, const GLenum*) {}

// glFramebufferTexture2DMultisampleEXT: one sample a pixel.
void glFramebufferTexture2DMultisampleEXT(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level, GLsizei) {
    glFramebufferTexture2D(target, attachment, textarget, texture, level);
}

// glRenderbufferStorageMultisampleEXT: one sample a pixel.
void glRenderbufferStorageMultisampleEXT(GLenum target, GLsizei, GLenum format, GLsizei width, GLsizei height) {
    glRenderbufferStorage(target, format, width, height);
}

// glDispatchCompute: no compute programs.
void glDispatchCompute(GLuint, GLuint, GLuint) {}

// glMemoryBarrier: nothing is deferred.
void glMemoryBarrier(GLbitfield) {}

// glGetProgramBinary: no cached binaries.
void glGetProgramBinary(GLuint, GLsizei, GLsizei* length, GLenum* format, void* binary) {
    if (length != nullptr) {
        *length = 0;
    }
    (void)format;
    (void)binary;
}

// glProgramBinary: a program from a binary is not supported.
void glProgramBinary(GLuint, GLenum, const void*, GLsizei) {}

// glProgramParameteri: no binary cache hints.
void glProgramParameteri(GLuint, GLenum, GLint) {}

// glClipControl: depth is the default 0..1 window range.
void glClipControl(GLenum, GLenum) {}

}  // namespace gl_software

namespace openrac::soft {

// Points the default framebuffer at `screen` (kept until changed).
void set_screen(const Screen& screen) {
    gl_software::state().screen = screen;
}

// The default framebuffer now.
Screen screen() {
    return gl_software::state().screen;
}

// The time spent rasterising draws since the last reset, in seconds.
double raster_seconds() {
    return gl_software::raster_seconds_state();
}

// Starts the raster timer again.
void reset_raster_timer() {
    gl_software::raster_seconds_state() = 0.0;
    g_raster_fragments = 0.0;
    g_raster_fragments_fast = 0.0;
    for (double& reason : g_raster_reason_fragments) {
        reason = 0.0;
    }
    g_raster_blend_seen[3] = 0;
}

// The fragments rasterised since the last reset.
double raster_fragments() {
    return g_raster_fragments;
}

// The fragment count, added to by the rasterizer.
double g_raster_fragments = 0.0;

// The fragments the fast paths drew.
double g_raster_fragments_fast = 0.0;

// The fragments of each kind of general-path draw.
double g_raster_reason_fragments[kRasterReasonCount] = {};

// The first non-standard blend of the frame.
unsigned g_raster_blend_seen[4] = {};


// The current program's kind, ProgramKind::None when none is in use.
ProgramKind active_program_kind() {
    const gl_software::ProgramObject* const program = gl_software::current_program_object();

    return program != nullptr ? program->kind : ProgramKind::None;
}

// The current program's uniforms; zero when no program is in use.
const UniformValues& active_uniforms() {
    static const UniformValues none{};
    const gl_software::ProgramObject* const program = gl_software::current_program_object();

    return program != nullptr ? program->uniforms : none;
}

// The id of the uniform named `name`, -1 for one the direct shader does not declare.
int uniform_id_for_name(const char* name) {
    // The table's names are the shader's own identifiers.
    static constexpr std::pair<const char*, UniformId> kNames[] = {
        {"textured", kTextured},
        {"tcc", kTcc},
        {"tfx", kTfx},
        {"tex_alpha_scale", kTexAlphaScale},
        {"fog_enable", kFogEnable},
        {"fog_colour", kFogColour},
        {"alpha_test", kAlphaTest},
        {"alpha_ref", kAlphaRef},
        {"alpha_keep_failing", kAlphaKeepFailing},
        {"distance_field", kDistanceField},
        {"sharpen_alpha", kSharpenAlpha},
        {"sharp_scale", kSharpScale},
        {"tex_T0", kTexT0},
        {"tex_T1", kTexT1},
        {"pixel_offset", kPixelOffset},
        {"source_scale", kSourceScale},
        {"source_fix", kSourceFix},
    };

    // A null name is no uniform.
    if (name == nullptr) {
        return -1;
    }

    for (const auto& [uniform_name, id] : kNames) {
        if (std::strcmp(name, uniform_name) == 0) {
            return static_cast<int>(id);
        }
    }

    return -1;
}

}  // namespace openrac::soft

namespace openrac::gl {

// The GL function table: every entry gl.h declares points at the software implementation of the
// same name (gl_software), so no loader is needed.
// NOLINTBEGIN(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables)
#define OPENRAC_GL_DEFINE(ret, name, params) PFN_##name name = &gl_software::name;
OPENRAC_GL_FUNCTIONS(OPENRAC_GL_DEFINE)
OPENRAC_GL_DESKTOP_FUNCTIONS(OPENRAC_GL_DEFINE)
OPENRAC_GL_ES_OPTIONAL_FUNCTIONS(OPENRAC_GL_DEFINE)
OPENRAC_GL_COMPUTE_FUNCTIONS(OPENRAC_GL_DEFINE)
OPENRAC_GL_PROGRAM_BINARY_FUNCTIONS(OPENRAC_GL_DEFINE)
#undef OPENRAC_GL_DEFINE
PFN_glClipControl glClipControl = &gl_software::glClipControl;
// NOLINTEND(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables)

// The software backend needs no loader: every entry is in place.
bool load(GetProcAddress, std::string&) {
    return true;
}

// True once load() has succeeded.
bool loaded() {
    return true;
}

// The software context is the desktop GL the port's sources are written for.
Api api() {
    return Api::Desktop;
}

// There is no Vulkan behind this GL.
bool is_vulkan() {
    return false;
}

// The extensions the software context lists: none.
bool has_extension(const char*) {
    return false;
}

// No driver compiles shaders on threads of its own.
bool parallel_shader_compile() {
    return false;
}

// Enhanced rendering is a Vulkan feature, and this is not Vulkan.
bool enhanced_rendering_enabled() {
    return false;
}

// Sets the choice enhanced_rendering_enabled() returns; nothing here can use it.
void set_enhanced_rendering(bool) {}

}  // namespace openrac::gl
