// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The Vulkan backend of openrac::gl for the 360 replay (vk_gl.h, ADR-013): the GL entry points
// the port's direct renderer calls, recorded as Vulkan commands on one command buffer and
// submitted when something needs the result (a copy, a readback, the end of a target). On the
// 360 the Vulkan is vulkan4xenon's; on the PC, the host driver's.
//
// The objects are GL's: textures with their sampler state, samplers, buffers, vertex arrays,
// framebuffers and renderbuffers, shaders and programs. A program's GLSL is looked up in the
// registered SPIR-V (register_shaders); its uniforms are the push constants the renderer writes
// with glUniform* and the samplers it binds with glUniform1i.

#include "vk_gl.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <regex>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>

#include <vulkan/vulkan.h>

#include "common/log.h"
#include "renderer/gl/gl.h"
#if defined(OPENRAC_VK_GL_GLSLANG)
#include "vk_gl_glslang.h"
#endif
#if defined(__XSDK__)
#include "vulkan4xenon.h"
#endif

namespace vk_gl_detail {

using namespace openrac::gl;

constexpr std::uint32_t kMaxAttributes = 16;
constexpr std::uint32_t kMaxTextureUnits = 8;

// ---- the Vulkan context ----

// The screen the default framebuffer is: its colour and depth images, one render pass over them.
struct Screen {
    int width = 512;
    int height = 448;
    bool made = false;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::uint32_t family = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkImage colour = VK_NULL_HANDLE;
    VkDeviceMemory colour_memory = VK_NULL_HANDLE;
    VkImageView colour_view = VK_NULL_HANDLE;
    VkImage depth = VK_NULL_HANDLE;
    VkDeviceMemory depth_memory = VK_NULL_HANDLE;
    VkImageView depth_view = VK_NULL_HANDLE;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    // The pass that clears: kept for the screen's life (a recorded pass must outlive its submit).
    VkRenderPass clear_pass = VK_NULL_HANDLE;
    // The pass being recorded, if one is open: its target and whether it was begun this flush.
    VkRenderPass open_pass = VK_NULL_HANDLE;
    VkFramebuffer open_framebuffer = VK_NULL_HANDLE;
    bool recording = false;
    // The memory a readback is copied into, and the staging a texture upload comes from, kept
    // between calls: the GPU heap is 256 MB, and a buffer a frame would exhaust it.
    VkBuffer readback = VK_NULL_HANDLE;
    VkDeviceMemory readback_memory = VK_NULL_HANDLE;
    VkDeviceSize readback_size = 0;
    void* readback_mapped = nullptr;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory = VK_NULL_HANDLE;
    VkDeviceSize staging_size = 0;
    void* staging_mapped = nullptr;
};

Screen& screen() {
    static Screen s;
    return s;
}

// The GPU bytes the backend holds, per kind, for the report (never freed per object here: the
// heap's use over a run is what matters).
struct Held {
    std::uint64_t textures = 0;
    std::uint64_t buffers = 0;
    std::uint64_t host = 0;
};

Held& held() {
    static Held h;
    return h;
}

bool ok(const char* call, VkResult result) {
    if (result == VK_SUCCESS) {
        return true;
    }
    openrac::log::warn("vk gl: {} returned {}", call, static_cast<int>(result));
    return false;
}

// The memory type of `bits` with the wanted properties, or 0 when none has them.
std::uint32_t memory_type(std::uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties properties;
    vkGetPhysicalDeviceMemoryProperties(screen().physical, &properties);
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) != 0 && (properties.memoryTypes[i].propertyFlags & want) == want) {
            return i;
        }
    }
    return 0;
}

// Makes the Vulkan instance, device, command buffer and the screen's images, once.
bool make_context();

// A persistent host-visible buffer, made or grown once: a frame's texture uploads and readbacks
// reuse it instead of allocating and freeing in the 256 MB GPU heap.
bool host_buffer(
    VkBuffer* buffer,
    VkDeviceMemory* memory,
    VkDeviceSize* size,
    void** mapped,
    VkDeviceSize bytes
) {
    Screen& s = screen();
    if (*buffer != VK_NULL_HANDLE && *size >= bytes) {
        return true;
    }
    if (*mapped != nullptr) {
        vkUnmapMemory(s.device, *memory);
        *mapped = nullptr;
    }
    vkDestroyBuffer(s.device, *buffer, nullptr);
    vkFreeMemory(s.device, *memory, nullptr);
    *buffer = VK_NULL_HANDLE;
    *memory = VK_NULL_HANDLE;
    *size = 0;

    const VkBufferCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = bytes,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };
    if (!ok("vkCreateBuffer", vkCreateBuffer(s.device, &info, nullptr, buffer))) {
        return false;
    }
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(s.device, *buffer, &requirements);
    const VkMemoryAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = memory_type(
            requirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        ),
    };
    if (!ok("vkAllocateMemory", vkAllocateMemory(s.device, &allocate, nullptr, memory))
        || !ok("vkBindBufferMemory", vkBindBufferMemory(s.device, *buffer, *memory, 0))
        || !ok("vkMapMemory", vkMapMemory(s.device, *memory, 0, VK_WHOLE_SIZE, 0, mapped))) {
        return false;
    }
    held().host += requirements.size;
    *size = bytes;
    return true;
}

// ---- objects ----

// A texture: an image and how it is sampled.
struct TextureObject {
    bool used = false;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    int width = 0;
    int height = 0;
    bool depth = false;
    unsigned min_filter = GL_NEAREST;
    unsigned mag_filter = GL_NEAREST;
    unsigned wrap_s = GL_REPEAT;
    unsigned wrap_t = GL_REPEAT;
    unsigned buffer_texture = 0;
};

struct SamplerObject {
    bool used = false;
    unsigned min_filter = GL_NEAREST;
    unsigned mag_filter = GL_NEAREST;
    unsigned wrap_s = GL_REPEAT;
    unsigned wrap_t = GL_REPEAT;
};

struct BufferObject {
    bool used = false;
    unsigned target = 0;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
};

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

struct VertexArrayObject {
    bool used = false;
    std::array<AttribPointer, kMaxAttributes> attributes{};
    unsigned element_buffer = 0;
};

struct RenderbufferObject {
    bool used = false;
    int width = 0;
    int height = 0;
    bool depth = false;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

// A program's uniform, from the registration: a sampler's binding, or a value's push offset.
struct UniformSlot {
    std::string name;
    bool sampler = false;
    std::uint32_t binding = 0;
    std::uint32_t offset = 0;
    // Declared as float in the shader: glUniform1i's value goes as the float it means (the
    // Xenos compiler has no int in a block, so the 360's shader declares them float).
    bool as_float = false;
};

struct ShaderObject {
    bool used = false;
    unsigned type = 0;
    std::string source;
};

struct ProgramObject {
    bool used = false;
    std::vector<unsigned> shaders;
    bool linked = false;
    VkShaderModule vertex = VK_NULL_HANDLE;
    VkShaderModule fragment = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    std::vector<UniformSlot> uniforms;
    // The uniforms' values, the size of their block, the buffer the shader reads them from and
    // the binding it is at.
    std::vector<std::uint8_t> values;
    std::uint32_t values_bytes = 0;
    std::uint32_t values_binding = 0;
    VkBuffer values_buffer = VK_NULL_HANDLE;
    VkDeviceMemory values_memory = VK_NULL_HANDLE;
    void* values_mapped = nullptr;
    // The texture unit each sampler binding reads.
    std::array<int, kMaxTextureUnits> sampler_units{};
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

std::vector<ShaderObject>& shader_objects() {
    static std::vector<ShaderObject> objects(1);
    return objects;
}

std::vector<ProgramObject>& program_objects() {
    static std::vector<ProgramObject> objects(1);
    return objects;
}

// A registered shader pair: the GLSL text of each stage and its SPIR-V.
struct Registered {
    std::string vertex_source;
    std::string fragment_source;
    std::vector<std::uint32_t> vertex;
    std::vector<std::uint32_t> fragment;
    std::vector<UniformSlot> uniforms;
};

std::vector<Registered>& registered() {
    static std::vector<Registered> entries;
    return entries;
}

// ---- the GLSL to Vulkan GLSL, and to SPIR-V ----

// The compiler the program objects use, when the build provides one (vk_gl_glslang.cpp).
using GlslCompiler = openrac::vk_gl::GlslCompiler;

GlslCompiler& compiler() {
    static GlslCompiler function = nullptr;
    return function;
}

// A uniform declaration of a stage, and where the linked program reads it.
struct Declared {
    std::string type;
    std::string name;
    std::string array;
    bool sampler = false;
    std::uint32_t binding = 0;
    std::uint32_t offset = 0;
    std::uint32_t alignment = 4;
    std::uint32_t size = 4;
};

// The std430 base alignment and size of a type (push constants' layout): what glslang checks the
// explicit offsets against.
void type_layout(const std::string& type, std::uint32_t* alignment, std::uint32_t* size) {
    if (type == "float" || type == "int" || type == "uint" || type == "bool") {
        *alignment = 4;
        *size = 4;
    } else if (type == "vec2" || type == "ivec2" || type == "uvec2") {
        *alignment = 8;
        *size = 8;
    } else if (type == "vec3" || type == "ivec3" || type == "uvec3") {
        *alignment = 16;
        *size = 12;
    } else if (type == "vec4" || type == "ivec4" || type == "uvec4") {
        *alignment = 16;
        *size = 16;
    } else if (type == "mat3") {
        *alignment = 16;
        *size = 48;
    } else if (type == "mat4") {
        *alignment = 16;
        *size = 64;
    } else {
        // What is not known is taken as wide as a vec4; glslang refuses a wrong layout.
        *alignment = 16;
        *size = 16;
    }
}

// The uniform declarations of a stage, in the order they appear.
std::vector<Declared> declarations(const std::string& source) {
    static const std::regex declaration(
        R"(^[ \t]*uniform[ \t]+([A-Za-z_][A-Za-z_0-9]*)[ \t]+([A-Za-z_][A-Za-z_0-9]*)[ \t]*(\[[^\]]*\])?[ \t]*;)",
        std::regex_constants::multiline
    );
    std::vector<Declared> found;
    for (std::sregex_iterator at(source.begin(), source.end(), declaration), end; at != end; ++at) {
        Declared declared;
        declared.type = (*at)[1];
        declared.name = (*at)[2];
        declared.array = (*at)[3];
        declared.sampler = declared.type.starts_with("sampler");
        found.push_back(std::move(declared));
    }
    return found;
}

// A value uniform's type as the block declares it: the Xenos compiler reads no int in a GLSL
// block (xsc's int_load takes HLSL's only), so an int is a float there - glUniform1i's value
// goes as the float it means (UniformSlot::as_float) and GLSL converts int literals.
std::string value_type(const std::string& type) {
    if (type == "int") {
        return "float";
    }
    if (type == "ivec2") {
        return "vec2";
    }
    if (type == "ivec3") {
        return "vec3";
    }
    if (type == "ivec4") {
        return "vec4";
    }
    if (type == "uint") {
        return "float";
    }
    return type;
}

// Links the two stages' uniforms - a name used by both is one uniform - into what the program
// reads: a sampler's binding, or a value's push constant offset, the same in both stages.
std::map<std::string, Declared> link_uniforms(
    const std::vector<Declared>& vertex, const std::vector<Declared>& fragment
) {
    std::map<std::string, Declared> linked;
    for (const std::vector<Declared>* stage : {&vertex, &fragment}) {
        for (const Declared& declared : *stage) {
            Declared& entry = linked[declared.name];
            if (entry.name.empty()) {
                entry = declared;
            }
        }
    }

    // Samplers by name, one binding each; values after them, each at its alignment.
    std::uint32_t binding = 0;
    std::uint32_t offset = 0;
    for (auto& [name, declared] : linked) {
        if (declared.sampler) {
            declared.binding = binding++;
            continue;
        }

        type_layout(declared.type, &declared.alignment, &declared.size);
        if (!declared.array.empty()) {
            const auto count = static_cast<std::uint32_t>(std::max(std::atoi(declared.array.c_str() + 1), 1));
            const std::uint32_t stride =
                (declared.size + declared.alignment - 1) / declared.alignment * declared.alignment;
            declared.size = stride * count;
        }
        offset = (offset + declared.alignment - 1) / declared.alignment * declared.alignment;
        declared.offset = offset;
        offset += declared.size;
    }
    return linked;
}

// The stage's source as Vulkan GLSL: its sampler uniforms with their bindings, its other uniforms
// in one push constant block whose members keep their names (the body is unchanged).
std::string vulkan_source(const std::string& source, const std::map<std::string, Declared>& linked, bool vertex) {
    static const std::regex declaration(
        R"(^[ \t]*uniform[ \t]+([A-Za-z_][A-Za-z_0-9]*)[ \t]+([A-Za-z_][A-Za-z_0-9]*)[ \t]*(\[[^\]]*\])?[ \t]*;)",
        std::regex_constants::multiline
    );
    static const std::regex version(
        R"(^#version[ \t]+410[ \t]+core)", std::regex_constants::multiline
    );

    // What this stage declares, once each, in the linked program's terms.
    std::vector<Declared> mine;
    for (const Declared& declared : declarations(source)) {
        const Declared& entry = linked.at(declared.name);
        if (std::none_of(mine.begin(), mine.end(), [&](const Declared& one) {
                return one.name == entry.name;
            })) {
            mine.push_back(entry);
        }
    }

    std::string prologue;
    for (const Declared& declared : mine) {
        if (declared.sampler) {
            prologue += "layout(set = 0, binding = " + std::to_string(declared.binding) + ") uniform "
                + declared.type + " " + declared.name + ";\n";
        }
    }
    // The values: one block, the same in both stages (a name both stages use must match), read
    // as a uniform buffer at the binding after the samplers.
    std::uint32_t samplers = 0;
    for (const auto& [name, declared] : linked) {
        samplers += declared.sampler ? 1u : 0u;
    }
    prologue += "layout(set = 0, binding = " + std::to_string(samplers) + ") uniform OpenracValues {\n";
    for (const auto& [name, declared] : linked) {
        if (!declared.sampler) {
            prologue += "    layout(offset = " + std::to_string(declared.offset) + ") "
                + value_type(declared.type) + " " + declared.name + declared.array + ";\n";
        }
    }
    prologue += "};\n";

    // The declarations out, the prologue after the version line.
    std::string text = std::regex_replace(source, declaration, "");
    text = std::regex_replace(text, version, "#version 450 core");

    // GL's window is y up and depth -1..1, Vulkan's y down and depth 0..1 (and it clips below
    // 0): the position the shader writes is a local, and each write to it also writes
    // gl_Position, flipped and shifted. (Reading gl_Position itself would be a load of an
    // output, which the Xenos compiler refuses, and a wrapper main with the shader's early
    // returns is a helper returning from more than one place, which it also refuses.)
    if (vertex) {
        static const std::regex position(R"(\bgl_Position\b)");
        static const std::regex invariant(
            R"(^[ \t]*invariant[ \t]+gl_Position[ \t]*;[ \t]*$)", std::regex_constants::multiline
        );
        static const std::regex store(R"(\bopenrac_position\s*=\s*([^;]*);)");
        prologue += "vec4 openrac_position;\n";
        text = std::regex_replace(text, invariant, "");
        text = std::regex_replace(text, position, "openrac_position");
        text = std::regex_replace(
            text,
            store,
            "openrac_position = $1; gl_Position = vec4(openrac_position.x, -openrac_position.y, "
            "(openrac_position.z + openrac_position.w) * 0.5, openrac_position.w);"
        );
    }

    const std::size_t line = text.find('\n');
    text.insert(line == std::string::npos ? 0 : line + 1, prologue);
    return text;
}

// A framebuffer: what it draws into.
struct FramebufferObject {
    bool used = false;
    unsigned colour_texture = 0;
    unsigned colour_renderbuffer = 0;
    unsigned depth_texture = 0;
    unsigned depth_renderbuffer = 0;
    // Made for its attachments: kept until one changes.
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    bool attached = false;
};

std::vector<FramebufferObject>& framebuffers() {
    static std::vector<FramebufferObject> objects(1);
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

struct State {
    int width = 512;
    int height = 448;
    unsigned draw_framebuffer = 0;
    unsigned read_framebuffer = 0;
    unsigned current_vertex_array = 0;
    unsigned bound_array_buffer = 0;
    unsigned bound_renderbuffer = 0;
    unsigned bound_program = 0;
    int active_unit = 0;
    std::array<unsigned, kMaxTextureUnits> bound_textures{};
    std::array<unsigned, kMaxTextureUnits> bound_samplers{};
    std::array<int, 4> viewport{0, 0, 512, 448};
    std::array<int, 4> scissor_box{0, 0, 512, 448};
    bool depth_test = false;
    unsigned depth_func = GL_LESS;
    bool depth_mask = true;
    unsigned stencil_func = GL_ALWAYS;
    int stencil_ref = 0;
    unsigned stencil_value_mask = 0xFF;
    unsigned stencil_write_mask = 0xFF;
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
    bool cull_face_on = false;
    unsigned cull_face = GL_BACK;
    unsigned front_face = GL_CCW;
    bool scissor_test = false;
    int unpack_alignment = 4;
    int pack_alignment = 4;
    // A clear asked for before the pass that does it.
    bool pending_clear_colour = false;
    bool pending_clear_depth = false;
    bool pending_clear_stencil = false;
};

State& state() {
    static State s;
    return s;
}

// ---- the command stream ----

// Ends the open render pass, if one is open.
void end_pass() {
    Screen& s = screen();
    if (s.open_pass != VK_NULL_HANDLE) {
        vkCmdEndRenderPass(s.commands);
        s.open_pass = VK_NULL_HANDLE;
        s.open_framebuffer = VK_NULL_HANDLE;
    }
}

// Submits what is recorded and waits for it.
bool flush() {
    Screen& s = screen();
    if (!s.recording) {
        return true;
    }
    end_pass();
    if (!ok("vkEndCommandBuffer", vkEndCommandBuffer(s.commands))) {
        return false;
    }
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &s.commands,
    };
    if (!ok("vkQueueSubmit", vkQueueSubmit(s.queue, 1, &submit, s.fence))
        || !ok("vkWaitForFences", vkWaitForFences(s.device, 1, &s.fence, VK_TRUE, UINT64_MAX))
        || !ok("vkResetFences", vkResetFences(s.device, 1, &s.fence))) {
        return false;
    }
    s.recording = false;
    return true;
}

// Starts recording, after the last submit.
bool begin() {
    Screen& s = screen();
    if (!s.made) {
        if (!make_context()) {
            return false;
        }
    }
    if (s.recording) {
        return true;
    }
    const VkCommandBufferBeginInfo info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!ok("vkResetCommandBuffer", vkResetCommandBuffer(s.commands, 0))
        || !ok("vkBeginCommandBuffer", vkBeginCommandBuffer(s.commands, &info))) {
        return false;
    }
    s.recording = true;
    return true;
}

// The colour image, size and pass of `framebuffer` (0 is the screen).
struct Target {
    VkImage colour = VK_NULL_HANDLE;
    VkImageLayout colour_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    int width = 0;
    int height = 0;
    bool depth = false;
};

Target target_of(unsigned framebuffer_name);

// Makes the framebuffer and pass of a framebuffer object from its attachments, once.
bool attach(FramebufferObject& fbo) {
    if (fbo.attached) {
        return true;
    }

    // The framebuffer is remade for new attachments, the old one let go first: it would otherwise
    // pile up in the GPU's memory. The pass stays (its formats do not change), so the pipelines
    // made for it stay valid.
    if (fbo.framebuffer != VK_NULL_HANDLE) {
        (void)flush();
        vkDestroyFramebuffer(screen().device, fbo.framebuffer, nullptr);
        fbo.framebuffer = VK_NULL_HANDLE;
    }

    VkImageView colour = VK_NULL_HANDLE;
    VkImageView depth = VK_NULL_HANDLE;
    int width = 0;
    int height = 0;
    if (TextureObject* const texture = object_at(textures(), fbo.colour_texture); texture != nullptr) {
        colour = texture->view;
        width = texture->width;
        height = texture->height;
    } else if (RenderbufferObject* const rb = object_at(renderbuffers(), fbo.colour_renderbuffer);
               rb != nullptr) {
        colour = rb->view;
        width = rb->width;
        height = rb->height;
    }
    if (TextureObject* const texture = object_at(textures(), fbo.depth_texture); texture != nullptr) {
        depth = texture->view;
        width = texture->width;
        height = texture->height;
    } else if (RenderbufferObject* const rb = object_at(renderbuffers(), fbo.depth_renderbuffer);
               rb != nullptr) {
        depth = rb->view;
        width = rb->width;
        height = rb->height;
    }

    // A framebuffer without a colour attachment draws nothing.
    if (colour == VK_NULL_HANDLE || width <= 0 || height <= 0) {
        return false;
    }

    std::array<VkAttachmentDescription, 2> attachments{};
    std::uint32_t count = 1;
    attachments[0] = VkAttachmentDescription{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
    };
    if (depth != VK_NULL_HANDLE) {
        attachments[1] = VkAttachmentDescription{
            .format = VK_FORMAT_D24_UNORM_S8_UINT,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
            .stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE,
            .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        };
        count = 2;
    }
    const VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth_reference = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    const VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &reference,
        .pDepthStencilAttachment = depth != VK_NULL_HANDLE ? &depth_reference : nullptr,
    };
    if (fbo.pass == VK_NULL_HANDLE) {
        const VkRenderPassCreateInfo pass_info = {
            .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
            .attachmentCount = count,
            .pAttachments = attachments.data(),
            .subpassCount = 1,
            .pSubpasses = &subpass,
        };
        if (!ok("vkCreateRenderPass", vkCreateRenderPass(screen().device, &pass_info, nullptr, &fbo.pass))) {
            return false;
        }
    }
    const VkImageView views[2] = {colour, depth};
    const VkFramebufferCreateInfo frame_info = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = fbo.pass,
        .attachmentCount = count,
        .pAttachments = views,
        .width = static_cast<std::uint32_t>(width),
        .height = static_cast<std::uint32_t>(height),
        .layers = 1,
    };
    if (!ok(
            "vkCreateFramebuffer",
            vkCreateFramebuffer(screen().device, &frame_info, nullptr, &fbo.framebuffer)
        )) {
        return false;
    }
    fbo.attached = true;
    return true;
}

Target target_of(unsigned framebuffer_name) {
    Screen& s = screen();
    State& st = state();

    // 0 is the screen.
    if (framebuffer_name == 0) {
        return Target{s.colour, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, s.pass, s.framebuffer,
                      st.width, st.height, true};
    }

    FramebufferObject* const fbo = object_at(framebuffers(), framebuffer_name);
    if (fbo == nullptr || !attach(*fbo)) {
        return {};
    }

    Target target;
    target.pass = fbo->pass;
    target.framebuffer = fbo->framebuffer;
    target.depth = fbo->depth_texture != 0 || fbo->depth_renderbuffer != 0;
    if (TextureObject* const texture = object_at(textures(), fbo->colour_texture); texture != nullptr) {
        target.colour = texture->image;
        target.colour_layout = texture->layout;
        target.width = texture->width;
        target.height = texture->height;
    } else if (RenderbufferObject* const rb = object_at(renderbuffers(), fbo->colour_renderbuffer);
               rb != nullptr) {
        target.colour = rb->image;
        target.width = rb->width;
        target.height = rb->height;
    }
    return target;
}

// Makes the pass of `framebuffer` current, with the pending clears done at its start.
bool begin_pass(VkRenderPass pass, VkFramebuffer framebuffer, int width, int height) {
    Screen& s = screen();
    State& st = state();
    if (!begin()) {
        return false;
    }
    if (s.open_pass == pass && s.open_framebuffer == framebuffer) {
        return true;
    }
    end_pass();

    std::array<VkClearValue, 2> clears{};
    clears[0].color = {.float32 = {
        st.clear_colour[0], st.clear_colour[1], st.clear_colour[2], st.clear_colour[3]
    }};
    clears[1].depthStencil = {.depth = static_cast<float>(st.clear_depth),
                             .stencil = static_cast<std::uint32_t>(st.clear_stencil)};
    const VkRenderPassBeginInfo info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = pass,
        .framebuffer = framebuffer,
        .renderArea = {{0, 0}, {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}},
        .clearValueCount = 2,
        .pClearValues = clears.data(),
    };
    vkCmdBeginRenderPass(s.commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    s.open_pass = pass;
    s.open_framebuffer = framebuffer;
    return true;
}

// Moves an image between layouts (the replay is in order, so only the layout matters).
void move(
    VkImage image,
    VkImageLayout from,
    VkImageLayout to,
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT
) {
    const bool to_attachment = to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
        || to == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const bool to_transfer = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
        || to == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    const VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = static_cast<VkAccessFlags>(
            from == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
                ? VK_ACCESS_TRANSFER_WRITE_BIT
                : from == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                ? VK_ACCESS_TRANSFER_READ_BIT
                : from == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ? VK_ACCESS_SHADER_READ_BIT : 0
        ),
        .dstAccessMask = static_cast<VkAccessFlags>(
            to_attachment
                ? VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                : to_transfer
                ? (to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL ? VK_ACCESS_TRANSFER_WRITE_BIT
                                                             : VK_ACCESS_TRANSFER_READ_BIT)
                : VK_ACCESS_SHADER_READ_BIT
        ),
        .oldLayout = from,
        .newLayout = to,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange = {aspect, 0, 1, 0, 1},
    };
    vkCmdPipelineBarrier(
        screen().commands,
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        0,
        0,
        nullptr,
        0,
        nullptr,
        1,
        &barrier
    );
}

// The bytes one texel of a Vulkan format takes.
std::size_t texel_bytes(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        case VK_FORMAT_R32G32_SFLOAT: return 8;
        case VK_FORMAT_R16G16_UNORM: return 4;
        case VK_FORMAT_R8G8_UNORM: return 2;
        case VK_FORMAT_D24_UNORM_S8_UINT: return 4;
        default: return 4;  // R8G8B8A8_UNORM and the packed 32-bit formats
    }
}

// The client image `pixels` as the texture's texels: GL's RGBA order for the 8-bit colour formats
// (RGB and RG widened, opaque), and the bytes as they are for the others (the float formats the
// renderer uploads are already in the shader's order).
std::vector<std::uint8_t> upload_bytes(
    VkFormat texture_format, int width, int height, unsigned format, unsigned type, const void* pixels
) {
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const std::size_t bytes = texel_bytes(texture_format);
    std::vector<std::uint8_t> out(count * bytes, 0);
    if (pixels == nullptr) {
        return out;
    }
    const auto* const source = static_cast<const std::uint8_t*>(pixels);

    // RGBA bytes is the format the renderer uploads.
    if (texture_format == VK_FORMAT_R8G8B8A8_UNORM && type == GL_UNSIGNED_BYTE) {
        for (std::size_t i = 0; i < count; ++i) {
            if (format == GL_RGBA) {
                std::memcpy(&out[i * 4], source + i * 4, 4);
            } else if (format == GL_RGB) {
                out[i * 4 + 0] = source[i * 3 + 0];
                out[i * 4 + 1] = source[i * 3 + 1];
                out[i * 4 + 2] = source[i * 3 + 2];
                out[i * 4 + 3] = 0xFF;
            } else if (format == GL_RG) {
                out[i * 4 + 0] = source[i * 2 + 0];
                out[i * 4 + 1] = source[i * 2 + 1];
                out[i * 4 + 3] = 0xFF;
            } else {
                std::memcpy(&out[i * 4], source + i * 4, 4);
            }
        }
        return out;
    }

    std::memcpy(out.data(), source, out.size());
    return out;
}

// ---- the shader and pipeline ----

// GL's blend factor as Vulkan's (the names GL and Vulkan share are their values).
VkBlendFactor blend_factor(unsigned factor) {
    switch (factor) {
        case GL_ZERO: return VK_BLEND_FACTOR_ZERO;
        case GL_ONE: return VK_BLEND_FACTOR_ONE;
        case GL_SRC_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
        case GL_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case GL_SRC_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
        case GL_ONE_MINUS_SRC_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case GL_DST_ALPHA: return VK_BLEND_FACTOR_DST_ALPHA;
        case GL_ONE_MINUS_DST_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case GL_DST_COLOR: return VK_BLEND_FACTOR_DST_COLOR;
        case GL_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case GL_CONSTANT_COLOR: return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case GL_ONE_MINUS_CONSTANT_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case GL_CONSTANT_ALPHA: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case GL_ONE_MINUS_CONSTANT_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        default: return VK_BLEND_FACTOR_ONE;
    }
}

VkBlendOp blend_op(unsigned equation) {
    switch (equation) {
        case GL_FUNC_SUBTRACT: return VK_BLEND_OP_SUBTRACT;
        case GL_FUNC_REVERSE_SUBTRACT: return VK_BLEND_OP_REVERSE_SUBTRACT;
        default: return VK_BLEND_OP_ADD;
    }
}

VkCompareOp compare_op(unsigned func) {
    switch (func) {
        case GL_NEVER: return VK_COMPARE_OP_NEVER;
        case GL_LESS: return VK_COMPARE_OP_LESS;
        case GL_EQUAL: return VK_COMPARE_OP_EQUAL;
        case GL_LEQUAL: return VK_COMPARE_OP_LESS_OR_EQUAL;
        case GL_GREATER: return VK_COMPARE_OP_GREATER;
        case GL_NOTEQUAL: return VK_COMPARE_OP_NOT_EQUAL;
        case GL_GEQUAL: return VK_COMPARE_OP_GREATER_OR_EQUAL;
        default: return VK_COMPARE_OP_ALWAYS;
    }
}

VkStencilOp stencil_op(unsigned op) {
    switch (op) {
        case GL_KEEP: return VK_STENCIL_OP_KEEP;
        case GL_ZERO: return VK_STENCIL_OP_ZERO;
        case GL_INCR_WRAP: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
        case GL_DECR_WRAP: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
        default: return VK_STENCIL_OP_KEEP;
    }
}

VkFormat attrib_format(const AttribPointer& attrib) {
    if (attrib.integer) {
        return attrib.size == 4 ? VK_FORMAT_R32G32B32A32_UINT
            : attrib.size == 3  ? VK_FORMAT_R32G32B32_UINT
            : attrib.size == 2  ? VK_FORMAT_R32G32_UINT
                                : VK_FORMAT_R32_UINT;
    }
    if (attrib.normalized && attrib.type == GL_UNSIGNED_BYTE) {
        return attrib.size == 4 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8_UNORM;
    }
    return attrib.size == 4 ? VK_FORMAT_R32G32B32A32_SFLOAT
        : attrib.size == 3  ? VK_FORMAT_R32G32B32_SFLOAT
        : attrib.size == 2  ? VK_FORMAT_R32G32_SFLOAT
                            : VK_FORMAT_R32_SFLOAT;
}

// A Vulkan handle's value for comparing: the headers make non-dispatchable handles a 64-bit
// integer or, on a 32-bit target, a pointer.
template <typename T>
unsigned long long handle_value(T handle) {
    if constexpr (std::is_pointer_v<T>) {
        return static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(handle));
    } else {
        return static_cast<unsigned long long>(handle);
    }
}

// What a pipeline was made for: the program, the vertex layout and the fixed state.
struct PipelineKey {
    unsigned program = 0;
    unsigned vertex_array = 0;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    unsigned blend_src = 0;
    unsigned blend_dst = 0;
    unsigned blend_src_alpha = 0;
    unsigned blend_dst_alpha = 0;
    unsigned blend_equation = 0;
    unsigned depth_func = 0;
    bool depth_test = false;
    bool depth_write = false;
    unsigned colour_mask = 0;
    bool cull_face = false;
    unsigned cull_mode = 0;
    unsigned front_face = 0;

    bool operator<(const PipelineKey& other) const {
        const auto rank = [](const PipelineKey& key) {
            return std::tuple{
                key.program,
                key.vertex_array,
                handle_value(key.pass),
                static_cast<unsigned>(key.topology),
                key.blend_src,
                key.blend_dst,
                key.blend_src_alpha,
                key.blend_dst_alpha,
                key.blend_equation,
                key.depth_func,
                key.depth_test,
                key.depth_write,
                key.colour_mask,
                key.cull_face,
                key.cull_mode,
                key.front_face
            };
        };
        return rank(*this) < rank(other);
    }
};

std::map<PipelineKey, VkPipeline>& pipelines() {
    static std::map<PipelineKey, VkPipeline> cache;
    return cache;
}

// The pipeline of the current program, vertex array and state for `pass`, made if it is new.
VkPipeline pipeline_for(VkRenderPass pass, VkPrimitiveTopology topology) {
    ProgramObject* const program = object_at(program_objects(), state().bound_program);
    if (program == nullptr || !program->linked) {
        return VK_NULL_HANDLE;
    }
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    std::array<AttribPointer, kMaxAttributes> attribs{};
    if (vao != nullptr) {
        attribs = vao->attributes;
    }

    State& st = state();
    PipelineKey key;
    key.program = state().bound_program;
    key.vertex_array = state().current_vertex_array;
    key.pass = pass;
    key.topology = topology;
    key.blend_src = st.blend_src;
    key.blend_dst = st.blend_dst;
    key.blend_src_alpha = st.blend_src_alpha;
    key.blend_dst_alpha = st.blend_dst_alpha;
    key.blend_equation = st.blend_equation;
    key.depth_func = st.depth_func;
    key.depth_test = st.depth_test;
    key.depth_write = st.depth_mask;
    key.colour_mask = static_cast<unsigned>(st.colour_mask[0]) | static_cast<unsigned>(st.colour_mask[1]) << 1
        | static_cast<unsigned>(st.colour_mask[2]) << 2 | static_cast<unsigned>(st.colour_mask[3]) << 3;
    key.cull_face = st.cull_face_on;
    key.cull_mode = st.cull_face;
    key.front_face = st.front_face;
    if (const auto found = pipelines().find(key); found != pipelines().end()) {
        return found->second;
    }

    // The vertex input: each enabled attribute, its buffer's stride and its offset.
    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    for (std::uint32_t i = 0; i < kMaxAttributes; ++i) {
        if (!attribs[i].enabled) {
            continue;
        }
        const auto binding = static_cast<std::uint32_t>(bindings.size());
        bindings.push_back({binding, static_cast<std::uint32_t>(attribs[i].stride), VK_VERTEX_INPUT_RATE_VERTEX});
        attributes.push_back({i, binding, attrib_format(attribs[i]), 0});
    }
    const VkPipelineVertexInputStateCreateInfo input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = static_cast<std::uint32_t>(bindings.size()),
        .pVertexBindingDescriptions = bindings.data(),
        .vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size()),
        .pVertexAttributeDescriptions = attributes.data(),
    };
    const VkPipelineInputAssemblyStateCreateInfo triangles = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = topology,
    };
    const VkViewport viewport = {0.0f, 0.0f, static_cast<float>(st.width), static_cast<float>(st.height), 0.0f, 1.0f};
    const VkRect2D scissor = {{0, 0}, {static_cast<std::uint32_t>(st.width), static_cast<std::uint32_t>(st.height)}};
    const VkPipelineViewportStateCreateInfo viewport_state = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .pViewports = &viewport,
        .scissorCount = 1,
        .pScissors = &scissor,
    };
    const VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = !st.cull_face_on ? VK_CULL_MODE_NONE
            : st.cull_face == GL_FRONT     ? VK_CULL_MODE_FRONT_BIT
                                          : VK_CULL_MODE_BACK_BIT,
        // The vertex shader flips y, which reverses a triangle's winding: GL's front face is
        // seen as the other.
        .frontFace = st.front_face == GL_CCW ? VK_FRONT_FACE_CLOCKWISE
                                            : VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    const VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineDepthStencilStateCreateInfo depth = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable = st.depth_test ? VK_TRUE : VK_FALSE,
        .depthWriteEnable = st.depth_mask ? VK_TRUE : VK_FALSE,
        .depthCompareOp = compare_op(st.depth_func),
        .stencilTestEnable = VK_FALSE,
    };
    const VkPipelineColorBlendAttachmentState attachment = {
        .blendEnable = st.blend ? VK_TRUE : VK_FALSE,
        .srcColorBlendFactor = blend_factor(st.blend_src),
        .dstColorBlendFactor = blend_factor(st.blend_dst),
        .colorBlendOp = blend_op(st.blend_equation),
        .srcAlphaBlendFactor = blend_factor(st.blend_src_alpha),
        .dstAlphaBlendFactor = blend_factor(st.blend_dst_alpha),
        .alphaBlendOp = blend_op(st.blend_equation),
        .colorWriteMask = static_cast<VkColorComponentFlags>(
            (st.colour_mask[0] ? VK_COLOR_COMPONENT_R_BIT : 0) | (st.colour_mask[1] ? VK_COLOR_COMPONENT_G_BIT : 0)
            | (st.colour_mask[2] ? VK_COLOR_COMPONENT_B_BIT : 0)
            | (st.colour_mask[3] ? VK_COLOR_COMPONENT_A_BIT : 0)
        ),
    };
    const VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &attachment,
        .blendConstants = {
            st.blend_colour[0], st.blend_colour[1], st.blend_colour[2], st.blend_colour[3]
        },
    };
    const VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    const VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamic_states,
    };
    const VkPipelineShaderStageCreateInfo stages[] = {
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = VK_SHADER_STAGE_VERTEX_BIT,
         .module = program->vertex,
         .pName = "main"},
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = program->fragment,
         .pName = "main"},
    };
    const VkGraphicsPipelineCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &input,
        .pInputAssemblyState = &triangles,
        .pViewportState = &viewport_state,
        .pRasterizationState = &raster,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depth,
        .pColorBlendState = &blend,
        .pDynamicState = &dynamic,
        .layout = program->layout,
        .renderPass = pass,
    };
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (!ok(
            "vkCreateGraphicsPipelines",
            vkCreateGraphicsPipelines(screen().device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline)
        )) {
        return VK_NULL_HANDLE;
    }
    pipelines()[key] = pipeline;
    return pipeline;
}

// The sampler a texture is read with, from its own state or the bound sampler object's.
VkSampler sampler_for(const TextureObject& texture) {
    struct Key {
        unsigned min_filter;
        unsigned mag_filter;
        unsigned wrap_s;
        unsigned wrap_t;
        bool operator<(const Key& other) const {
            return std::memcmp(this, &other, sizeof *this) < 0;
        }
    };
    static std::map<Key, VkSampler> cache;

    const SamplerObject* const sampler =
        object_at(samplers(), state().bound_samplers[state().active_unit]);
    const unsigned min_filter = sampler != nullptr ? sampler->min_filter : texture.min_filter;
    const unsigned mag_filter = sampler != nullptr ? sampler->mag_filter : texture.mag_filter;
    const unsigned wrap_s = sampler != nullptr ? sampler->wrap_s : texture.wrap_s;
    const unsigned wrap_t = sampler != nullptr ? sampler->wrap_t : texture.wrap_t;
    const Key key{min_filter, mag_filter, wrap_s, wrap_t};
    if (const auto found = cache.find(key); found != cache.end()) {
        return found->second;
    }

    const auto filter = [](unsigned gl_filter) {
        return gl_filter == GL_LINEAR || gl_filter == GL_LINEAR_MIPMAP_LINEAR ? VK_FILTER_LINEAR
                                                                             : VK_FILTER_NEAREST;
    };
    const auto address = [](unsigned wrap) {
        return wrap == GL_CLAMP_TO_EDGE ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE
                                       : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    };
    const VkSamplerCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = filter(mag_filter),
        .minFilter = filter(min_filter),
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = address(wrap_s),
        .addressModeV = address(wrap_t),
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    VkSampler made = VK_NULL_HANDLE;
    if (!ok("vkCreateSampler", vkCreateSampler(screen().device, &info, nullptr, &made))) {
        return VK_NULL_HANDLE;
    }
    cache[key] = made;
    return made;
}

// ---- the screen and its images ----

bool make_image(
    VkFormat format,
    VkImageUsageFlags usage,
    VkImageAspectFlags aspect,
    int width,
    int height,
    VkImage* image,
    VkDeviceMemory* memory,
    VkImageView* view
) {
    const VkImageCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
    };
    if (!ok("vkCreateImage", vkCreateImage(screen().device, &info, nullptr, image))) {
        return false;
    }
    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(screen().device, *image, &requirements);
    const VkMemoryAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = memory_type(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
    };
    if (!ok("vkAllocateMemory", vkAllocateMemory(screen().device, &allocate, nullptr, memory))
        || !ok("vkBindImageMemory", vkBindImageMemory(screen().device, *image, *memory, 0))) {
        return false;
    }
    held().textures += requirements.size;
    const VkImageViewCreateInfo view_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = *image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .subresourceRange = {aspect, 0, 1, 0, 1},
    };
    return ok("vkCreateImageView", vkCreateImageView(screen().device, &view_info, nullptr, view));
}

bool make_screen() {
    Screen& s = screen();
    State& st = state();

    // The colour the game draws and reads back, and the depth it tests.
    if (!make_image(
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            st.width,
            st.height,
            &s.colour,
            &s.colour_memory,
            &s.colour_view
        )) {
        return false;
    }
    if (!make_image(
            VK_FORMAT_D24_UNORM_S8_UINT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
            st.width,
            st.height,
            &s.depth,
            &s.depth_memory,
            &s.depth_view
        )) {
        return false;
    }
    const VkAttachmentDescription attachments[2] = {
        {.format = VK_FORMAT_R8G8B8A8_UNORM,
         .samples = VK_SAMPLE_COUNT_1_BIT,
         .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
         .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
         .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
         .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
        {.format = VK_FORMAT_D24_UNORM_S8_UINT,
         .samples = VK_SAMPLE_COUNT_1_BIT,
         .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
         .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
         .stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE,
         .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
         .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
    };
    const VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth_reference = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    const VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &reference,
        .pDepthStencilAttachment = &depth_reference,
    };
    const VkRenderPassCreateInfo pass_info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 2,
        .pAttachments = attachments,
        .subpassCount = 1,
        .pSubpasses = &subpass,
    };
    if (!ok("vkCreateRenderPass", vkCreateRenderPass(s.device, &pass_info, nullptr, &s.pass))) {
        return false;
    }
    const VkImageView views[2] = {s.colour_view, s.depth_view};
    const VkFramebufferCreateInfo frame_info = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = s.pass,
        .attachmentCount = 2,
        .pAttachments = views,
        .width = static_cast<std::uint32_t>(st.width),
        .height = static_cast<std::uint32_t>(st.height),
        .layers = 1,
    };
    if (!ok("vkCreateFramebuffer", vkCreateFramebuffer(s.device, &frame_info, nullptr, &s.framebuffer))) {
        return false;
    }

    // The clearing pass: compatible with every framebuffer of the same attachment formats.
    const VkAttachmentDescription clears[2] = {
        {.format = VK_FORMAT_R8G8B8A8_UNORM,
         .samples = VK_SAMPLE_COUNT_1_BIT,
         .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
         .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
         .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
         .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
        {.format = VK_FORMAT_D24_UNORM_S8_UINT,
         .samples = VK_SAMPLE_COUNT_1_BIT,
         .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
         .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
         .stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE,
         .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
         .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
    };
    const VkSubpassDescription clear_subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &reference,
        .pDepthStencilAttachment = &depth_reference,
    };
    const VkRenderPassCreateInfo clear_info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 2,
        .pAttachments = clears,
        .subpassCount = 1,
        .pSubpasses = &clear_subpass,
    };
    return ok("vkCreateRenderPass", vkCreateRenderPass(s.device, &clear_info, nullptr, &s.clear_pass));
}

bool make_context() {
    Screen& s = screen();

    if (s.made) {
        return true;
    }

    const VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "openrac",
        .apiVersion = VK_API_VERSION_1_0,
    };
    // On the console the display's surface and swapchain are made on this instance and device
    // (vk_present.cpp shares them); the host's test asks for no extension.
    static const char* const kConsoleInstanceExtensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_DISPLAY_EXTENSION_NAME};
    static const char* const kConsoleDeviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    const VkInstanceCreateInfo instance_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
#if defined(__XSDK__)
        .enabledExtensionCount = 2,
        .ppEnabledExtensionNames = kConsoleInstanceExtensions,
#endif
    };
    if (!ok("vkCreateInstance", vkCreateInstance(&instance_info, nullptr, &s.instance))) {
        return false;
    }
    std::uint32_t count = 1;
    if (!ok("vkEnumeratePhysicalDevices", vkEnumeratePhysicalDevices(s.instance, &count, &s.physical))) {
        return false;
    }

    // The queue family with graphics.
    std::uint32_t family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(s.physical, &family_count, nullptr);
    std::vector<VkQueueFamilyProperties> families(family_count);
    vkGetPhysicalDeviceQueueFamilyProperties(s.physical, &family_count, families.data());
    std::uint32_t family = 0;
    for (std::uint32_t i = 0; i < family_count; ++i) {
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0) {
            family = i;
            break;
        }
    }
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = family,
        .queueCount = 1,
        .pQueuePriorities = &priority,
    };
    const VkDeviceCreateInfo device_info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &queue,
#if defined(__XSDK__)
        .enabledExtensionCount = 1,
        .ppEnabledExtensionNames = kConsoleDeviceExtensions,
#endif
    };
    if (!ok("vkCreateDevice", vkCreateDevice(s.physical, &device_info, nullptr, &s.device))) {
        return false;
    }
    vkGetDeviceQueue(s.device, family, 0, &s.queue);
    s.family = family;

    const VkCommandPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = family,
    };
    const VkCommandBufferAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    const VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (!ok("vkCreateCommandPool", vkCreateCommandPool(s.device, &pool_info, nullptr, &s.pool))) {
        return false;
    }
    VkCommandBufferAllocateInfo buffers = allocate;
    buffers.commandPool = s.pool;
    if (!ok("vkAllocateCommandBuffers", vkAllocateCommandBuffers(s.device, &buffers, &s.commands))
        || !ok("vkCreateFence", vkCreateFence(s.device, &fence, nullptr, &s.fence))) {
        return false;
    }

    // The screen's images start as their attachments, cleared by the first pass.
    if (!make_screen()) {
        return false;
    }
    const VkCommandBufferBeginInfo begin_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!ok("vkBeginCommandBuffer", vkBeginCommandBuffer(s.commands, &begin_info))) {
        return false;
    }
    s.recording = true;
    move(s.colour, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    move(
        s.depth,
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT
    );
    if (!flush()) {
        return false;
    }
    s.made = true;
    return true;
}

}  // namespace vk_gl_detail

namespace vk_gl_gl {

using namespace openrac::gl;
using namespace vk_gl_detail;

// ---- state ----

void glEnable(GLenum cap) {
    State& st = state();
    switch (cap) {
        case GL_DEPTH_TEST: st.depth_test = true; break;
        case GL_BLEND: st.blend = true; break;
        case GL_CULL_FACE: st.cull_face_on = true; break;
        case GL_SCISSOR_TEST: st.scissor_test = true; break;
        default: break;
    }
}

void glDisable(GLenum cap) {
    State& st = state();
    switch (cap) {
        case GL_DEPTH_TEST: st.depth_test = false; break;
        case GL_BLEND: st.blend = false; break;
        case GL_CULL_FACE: st.cull_face_on = false; break;
        case GL_SCISSOR_TEST: st.scissor_test = false; break;
        default: break;
    }
}

void glDepthFunc(GLenum func) {
    state().depth_func = func;
}

void glDepthMask(GLboolean flag) {
    state().depth_mask = flag != 0;
}

void glBlendFuncSeparate(GLenum src_rgb, GLenum dst_rgb, GLenum src_a, GLenum dst_a) {
    State& st = state();
    st.blend_src = src_rgb;
    st.blend_dst = dst_rgb;
    st.blend_src_alpha = src_a;
    st.blend_dst_alpha = dst_a;
}

void glBlendEquation(GLenum mode) {
    state().blend_equation = mode;
}

void glBlendColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    state().blend_colour = {r, g, b, a};
}

void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    state().colour_mask = {r != 0, g != 0, b != 0, a != 0};
}

void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    state().clear_colour = {r, g, b, a};
}

void glClearDepth(GLdouble depth) {
    state().clear_depth = depth;
}

void glClearStencil(GLint s) {
    state().clear_stencil = s;
}

void glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    state().viewport = {x, y, width, height};
}

void glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {
    // GL's window coordinates have the first row at the bottom; the picture's is on top.
    State& st = state();
    st.scissor_box = {x, st.height - y - height, width, height};
}

void glClear(GLbitfield mask) {
    State& st = state();
    const Target target = target_of(st.draw_framebuffer);
    if (target.pass == VK_NULL_HANDLE) {
        return;
    }
    if (!begin()) {
        return;
    }
    end_pass();

    std::array<VkClearValue, 2> clears{};
    clears[0].color = {.float32 = {
        st.clear_colour[0], st.clear_colour[1], st.clear_colour[2], st.clear_colour[3]
    }};
    clears[1].depthStencil = {.depth = static_cast<float>(st.clear_depth),
                             .stencil = static_cast<std::uint32_t>(st.clear_stencil)};

    // A pass of its own that clears what the mask names, then leaves the attachment as it is. It
    // is kept by the mask and the target's depth: a recorded pass must outlive its submit.
    static std::map<unsigned, VkRenderPass> passes;
    const unsigned key = static_cast<unsigned>(mask) | (target.depth ? 0x10000u : 0u);
    VkRenderPass& pass = passes[key];
    if (pass == VK_NULL_HANDLE) {
        const VkAttachmentDescription attachments[2] = {
            {.format = VK_FORMAT_R8G8B8A8_UNORM,
             .samples = VK_SAMPLE_COUNT_1_BIT,
             .loadOp = (mask & GL_COLOR_BUFFER_BIT) != 0 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
             .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
             .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
             .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
             .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
             .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
            {.format = VK_FORMAT_D24_UNORM_S8_UINT,
             .samples = VK_SAMPLE_COUNT_1_BIT,
             .loadOp = (mask & GL_DEPTH_BUFFER_BIT) != 0 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
             .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
             .stencilLoadOp = (mask & GL_STENCIL_BUFFER_BIT) != 0 ? VK_ATTACHMENT_LOAD_OP_CLEAR
                                                                 : VK_ATTACHMENT_LOAD_OP_LOAD,
             .stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE,
             .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
             .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
        };
        const VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        const VkAttachmentReference depth_reference = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        const VkSubpassDescription subpass = {
            .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
            .colorAttachmentCount = 1,
            .pColorAttachments = &reference,
            .pDepthStencilAttachment = target.depth ? &depth_reference : nullptr,
        };
        const VkRenderPassCreateInfo pass_info = {
            .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
            .attachmentCount = target.depth ? 2u : 1u,
            .pAttachments = attachments,
            .subpassCount = 1,
            .pSubpasses = &subpass,
        };
        if (!ok("vkCreateRenderPass", vkCreateRenderPass(screen().device, &pass_info, nullptr, &pass))) {
            passes.erase(key);
            return;
        }
    }
    const VkRenderPassBeginInfo info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = pass,
        .framebuffer = target.framebuffer,
        .renderArea = {{0, 0}, {static_cast<std::uint32_t>(target.width), static_cast<std::uint32_t>(target.height)}},
        .clearValueCount = 2,
        .pClearValues = clears.data(),
    };
    vkCmdBeginRenderPass(screen().commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(screen().commands);
}

// ---- framebuffers ----

void glGenFramebuffers(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(framebuffers());
    }
}

void glDeleteFramebuffers(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        FramebufferObject* const fbo = object_at(framebuffers(), names[i]);
        if (fbo != nullptr) {
            *fbo = FramebufferObject{};
        }
    }
}

void glBindFramebuffer(GLenum target, GLuint framebuffer) {
    if (target == GL_READ_FRAMEBUFFER) {
        state().read_framebuffer = framebuffer;
    } else if (target == GL_DRAW_FRAMEBUFFER) {
        state().draw_framebuffer = framebuffer;
    } else {
        state().draw_framebuffer = framebuffer;
        state().read_framebuffer = framebuffer;
    }
}

void glFramebufferTexture2D(GLenum, GLenum attachment, GLenum, GLuint texture, GLint) {
    FramebufferObject* const fbo = object_at(framebuffers(), state().draw_framebuffer);
    if (fbo == nullptr) {
        return;
    }
    if (attachment == GL_COLOR_ATTACHMENT0) {
        fbo->colour_texture = texture;
    } else {
        fbo->depth_texture = texture;
    }
    fbo->attached = false;
}

void glFramebufferRenderbuffer(GLenum, GLenum attachment, GLenum, GLuint renderbuffer) {
    FramebufferObject* const fbo = object_at(framebuffers(), state().draw_framebuffer);
    if (fbo == nullptr) {
        return;
    }
    if (attachment == GL_COLOR_ATTACHMENT0) {
        fbo->colour_renderbuffer = renderbuffer;
    } else {
        fbo->depth_renderbuffer = renderbuffer;
    }
    fbo->attached = false;
}

GLenum glCheckFramebufferStatus(GLenum) {
    return GL_FRAMEBUFFER_COMPLETE;
}

// ---- renderbuffers ----

void glGenRenderbuffers(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(renderbuffers());
    }
}

void glDeleteRenderbuffers(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (RenderbufferObject* const rb = object_at(renderbuffers(), names[i]); rb != nullptr) {
            *rb = RenderbufferObject{};
        }
    }
}

void glBindRenderbuffer(GLenum, GLuint renderbuffer) {
    state().bound_renderbuffer = renderbuffer;
}

void glRenderbufferStorage(GLenum, GLenum format, GLsizei width, GLsizei height) {
    RenderbufferObject* const rb = object_at(renderbuffers(), state().bound_renderbuffer);
    if (rb == nullptr) {
        return;
    }
    if (!flush()) {
        return;
    }
    rb->width = width;
    rb->height = height;
    rb->depth = format == GL_DEPTH_COMPONENT || format == GL_DEPTH_COMPONENT24
        || format == GL_DEPTH24_STENCIL8 || format == GL_DEPTH_COMPONENT32F;
    if (!begin()) {
        return;
    }
    if (rb->depth) {
        (void)make_image(
            VK_FORMAT_D24_UNORM_S8_UINT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
            width,
            height,
            &rb->image,
            &rb->memory,
            &rb->view
        );
        move(rb->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
             VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
    } else {
        (void)make_image(
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT
                | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            width,
            height,
            &rb->image,
            &rb->memory,
            &rb->view
        );
        move(rb->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }
    (void)flush();
}

// ---- textures ----

void glGenTextures(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(textures());
    }
}

void glDeleteTextures(GLsizei n, const GLuint* names) {
    (void)flush();
    for (GLsizei i = 0; i < n; ++i) {
        if (TextureObject* const texture = object_at(textures(), names[i]); texture != nullptr) {
            vkDestroyImageView(screen().device, texture->view, nullptr);
            vkDestroyImage(screen().device, texture->image, nullptr);
            vkFreeMemory(screen().device, texture->memory, nullptr);
            *texture = TextureObject{};
        }
    }
}

void glActiveTexture(GLenum texture) {
    state().active_unit = std::clamp<int>(static_cast<int>(texture - GL_TEXTURE0), 0, kMaxTextureUnits - 1);
}

void glBindTexture(GLenum, GLuint texture) {
    state().bound_textures[state().active_unit] = texture;
}

void glTexParameteri(GLenum, GLenum pname, GLint param) {
    TextureObject* const texture = object_at(textures(), state().bound_textures[state().active_unit]);
    if (texture == nullptr) {
        return;
    }
    switch (pname) {
        case GL_TEXTURE_MIN_FILTER: texture->min_filter = param; break;
        case GL_TEXTURE_MAG_FILTER: texture->mag_filter = param; break;
        case GL_TEXTURE_WRAP_S: texture->wrap_s = param; break;
        case GL_TEXTURE_WRAP_T: texture->wrap_t = param; break;
        default: break;
    }
}

void glTexParameterf(GLenum target, GLenum pname, GLfloat param) {
    glTexParameteri(target, pname, static_cast<GLint>(param));
}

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
    TextureObject* const texture = object_at(textures(), state().bound_textures[state().active_unit]);
    if (texture == nullptr || width <= 0 || height <= 0) {
        return;
    }
    if (!flush()) {
        return;
    }

    // The GL format as Vulkan's: the colour formats the replay uploads, and depth.
    VkFormat vk_format = VK_FORMAT_R8G8B8A8_UNORM;
    bool depth = false;
    switch (internal_format) {
        case GL_RGBA32F: vk_format = VK_FORMAT_R32G32B32A32_SFLOAT; break;
        case GL_RG16: vk_format = VK_FORMAT_R16G16_UNORM; break;
        case GL_RG8: vk_format = VK_FORMAT_R8G8_UNORM; break;
        case GL_RG32F: vk_format = VK_FORMAT_R32G32_SFLOAT; break;
        case GL_RGBA16F: vk_format = VK_FORMAT_R16G16B16A16_SFLOAT; break;
        case GL_R11F_G11F_B10F: vk_format = VK_FORMAT_B10G11R11_UFLOAT_PACK32; break;
        case GL_DEPTH_COMPONENT:
        case GL_DEPTH_COMPONENT24:
        case GL_DEPTH24_STENCIL8:
        case GL_DEPTH_COMPONENT32F:
            vk_format = VK_FORMAT_D24_UNORM_S8_UINT;
            depth = true;
            break;
        default: break;
    }

    // The sampler state stays with the name; the image is replaced.
    const unsigned min_filter = texture->min_filter;
    const unsigned mag_filter = texture->mag_filter;
    const unsigned wrap_s = texture->wrap_s;
    const unsigned wrap_t = texture->wrap_t;
    if (texture->image != VK_NULL_HANDLE) {
        vkDestroyImageView(screen().device, texture->view, nullptr);
        vkDestroyImage(screen().device, texture->image, nullptr);
        vkFreeMemory(screen().device, texture->memory, nullptr);
    }
    *texture = TextureObject{};
    texture->used = true;
    texture->min_filter = min_filter;
    texture->mag_filter = mag_filter;
    texture->wrap_s = wrap_s;
    texture->wrap_t = wrap_t;
    texture->width = width;
    texture->height = height;
    texture->format = vk_format;
    texture->depth = depth;
    if (!begin()) {
        return;
    }

    const VkImageUsageFlags usage = (depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                          : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
        | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!make_image(
            vk_format,
            usage,
            depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_COLOR_BIT,
            width,
            height,
            &texture->image,
            &texture->memory,
            &texture->view
        )) {
        return;
    }
    if (depth) {
        texture->layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        move(
            texture->image,
            VK_IMAGE_LAYOUT_UNDEFINED,
            texture->layout,
            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT
        );
    } else if (pixels == nullptr) {
        texture->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        move(texture->image, VK_IMAGE_LAYOUT_UNDEFINED, texture->layout);
    } else {
        move(texture->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

        // The picture's bytes into the texture, from the persistent staging buffer.
        const std::vector<std::uint8_t> texels =
            upload_bytes(vk_format, width, height, format, type, pixels);
        Screen& s = screen();
        if (!host_buffer(&s.staging, &s.staging_memory, &s.staging_size, &s.staging_mapped, texels.size())) {
            return;
        }
        std::memcpy(s.staging_mapped, texels.data(), texels.size());
        const VkBufferImageCopy region = {
            .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
            .imageExtent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1},
        };
        vkCmdCopyBufferToImage(
            screen().commands, s.staging, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region
        );
        texture->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        move(texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, texture->layout);
        (void)flush();
    }
}

void glTexSubImage2D(
    GLenum,
    GLint,
    GLint x,
    GLint y,
    GLsizei width,
    GLsizei height,
    GLenum format,
    GLenum type,
    const void* pixels
) {
    TextureObject* const texture = object_at(textures(), state().bound_textures[state().active_unit]);
    if (texture == nullptr || pixels == nullptr || width <= 0 || height <= 0) {
        return;
    }
    if (!flush() || !begin()) {
        return;
    }
    const std::vector<std::uint8_t> texels =
        upload_bytes(texture->format, width, height, format, type, pixels);
    const VkDeviceSize bytes = texels.size();
    Screen& s = screen();
    if (!host_buffer(&s.staging, &s.staging_memory, &s.staging_size, &s.staging_mapped, texels.size())) {
        return;
    }
    std::memcpy(s.staging_mapped, texels.data(), texels.size());
    move(texture->image, texture->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkBufferImageCopy region = {
        .bufferOffset = 0,
        .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .imageOffset = {x, y, 0},
        .imageExtent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1},
    };
    vkCmdCopyBufferToImage(
        screen().commands, s.staging, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region
    );
    move(texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    texture->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    (void)flush();
}

// ---- samplers ----

void glGenSamplers(GLsizei count, GLuint* names) {
    for (GLsizei i = 0; i < count; ++i) {
        names[i] = make_name(samplers());
    }
}

void glDeleteSamplers(GLsizei count, const GLuint* names) {
    for (GLsizei i = 0; i < count; ++i) {
        if (SamplerObject* const sampler = object_at(samplers(), names[i]); sampler != nullptr) {
            *sampler = SamplerObject{};
        }
    }
}

void glBindSampler(GLuint unit, GLuint sampler) {
    state().bound_samplers[unit] = sampler;
}

void glSamplerParameteri(GLuint sampler_name, GLenum pname, GLint param) {
    SamplerObject* const sampler = object_at(samplers(), sampler_name);
    if (sampler == nullptr) {
        return;
    }
    switch (pname) {
        case GL_TEXTURE_MIN_FILTER: sampler->min_filter = param; break;
        case GL_TEXTURE_MAG_FILTER: sampler->mag_filter = param; break;
        case GL_TEXTURE_WRAP_S: sampler->wrap_s = param; break;
        case GL_TEXTURE_WRAP_T: sampler->wrap_t = param; break;
        default: break;
    }
}

// ---- buffers and vertex arrays ----

void glGenBuffers(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(buffers());
    }
}

void glDeleteBuffers(GLsizei n, const GLuint* names) {
    (void)flush();
    for (GLsizei i = 0; i < n; ++i) {
        if (BufferObject* const buffer = object_at(buffers(), names[i]); buffer != nullptr) {
            if (buffer->mapped != nullptr) {
                vkUnmapMemory(screen().device, buffer->memory);
            }
            vkDestroyBuffer(screen().device, buffer->buffer, nullptr);
            vkFreeMemory(screen().device, buffer->memory, nullptr);
            *buffer = BufferObject{};
        }
    }
}

void glBindBuffer(GLenum target, GLuint buffer) {
    if (target == GL_ELEMENT_ARRAY_BUFFER) {
        if (VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
            vao != nullptr) {
            vao->element_buffer = buffer;
        }
    } else {
        state().bound_array_buffer = buffer;
    }
    if (BufferObject* const object = object_at(buffers(), buffer); object != nullptr) {
        object->target = target;
    }
}

void glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum) {
    BufferObject* const buffer = object_at(buffers(), state().bound_array_buffer);
    if (buffer == nullptr || size <= 0) {
        return;
    }
    buffer->target = target;
    // A buffer that already holds as much is kept and written over: the renderer streams its
    // vertices through one name every frame, and a new allocation each time fragments the
    // console's 256 MB GPU heap until it is gone.
    if (buffer->buffer != VK_NULL_HANDLE && buffer->size >= static_cast<VkDeviceSize>(size)) {
        if (data != nullptr && buffer->mapped != nullptr) {
            std::memcpy(buffer->mapped, data, static_cast<std::size_t>(size));
        }
        return;
    }
    if (!flush()) {
        return;
    }
    // Grew to twice what it was (or the size), so a slow growth does not reallocate often.
    const VkDeviceSize capacity = std::max(static_cast<VkDeviceSize>(size), buffer->size * 2);
    if (buffer->mapped != nullptr) {
        vkUnmapMemory(screen().device, buffer->memory);
    }
    vkDestroyBuffer(screen().device, buffer->buffer, nullptr);
    vkFreeMemory(screen().device, buffer->memory, nullptr);
    *buffer = BufferObject{};
    buffer->used = true;
    buffer->target = target;
    buffer->size = capacity;
    if (!begin()) {
        return;
    }
    const VkBufferCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = buffer->size,
        .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT
            | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };
    if (!ok("vkCreateBuffer", vkCreateBuffer(screen().device, &info, nullptr, &buffer->buffer))) {
        return;
    }
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(screen().device, buffer->buffer, &requirements);
    const VkMemoryAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = memory_type(
            requirements.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        ),
    };
    if (!ok("vkAllocateMemory", vkAllocateMemory(screen().device, &allocate, nullptr, &buffer->memory))
        || !ok("vkBindBufferMemory", vkBindBufferMemory(screen().device, buffer->buffer, buffer->memory, 0))
        || !ok(
            "vkMapMemory",
            vkMapMemory(screen().device, buffer->memory, 0, VK_WHOLE_SIZE, 0, &buffer->mapped)
        )) {
        return;
    }
    held().buffers += requirements.size;
    if (data != nullptr) {
        std::memcpy(buffer->mapped, data, static_cast<std::size_t>(size));
    }
}

void glBufferSubData(GLenum, GLintptr offset, GLsizeiptr size, const void* data) {
    BufferObject* const buffer = object_at(buffers(), state().bound_array_buffer);
    if (buffer == nullptr || buffer->mapped == nullptr || data == nullptr || offset < 0 || size <= 0
        || static_cast<VkDeviceSize>(offset + size) > buffer->size) {
        return;
    }
    std::memcpy(static_cast<std::uint8_t*>(buffer->mapped) + offset, data, static_cast<std::size_t>(size));
}

void glGenVertexArrays(GLsizei n, GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        names[i] = make_name(vertex_arrays());
    }
}

void glDeleteVertexArrays(GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (VertexArrayObject* const vao = object_at(vertex_arrays(), names[i]); vao != nullptr) {
            *vao = VertexArrayObject{};
        }
    }
}

void glBindVertexArray(GLuint array) {
    state().current_vertex_array = array;
}

void glEnableVertexAttribArray(GLuint index) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < kMaxAttributes) {
        vao->attributes[index].enabled = true;
    }
}

void glVertexAttribPointer(
    GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer
) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < kMaxAttributes) {
        AttribPointer& attrib = vao->attributes[index];
        attrib.buffer = state().bound_array_buffer;
        attrib.size = size;
        attrib.type = type;
        attrib.normalized = normalized != 0;
        attrib.stride = stride;
        attrib.offset = reinterpret_cast<std::ptrdiff_t>(pointer);
        attrib.integer = false;
    }
}

void glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const void* pointer) {
    glVertexAttribPointer(index, size, type, GL_FALSE, stride, pointer);
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < kMaxAttributes) {
        vao->attributes[index].integer = true;
    }
}

void glVertexAttribDivisor(GLuint index, GLuint divisor) {
    VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    if (vao != nullptr && index < kMaxAttributes) {
        vao->attributes[index].divisor = divisor;
    }
}

// ---- shaders and programs ----

GLuint glCreateShader(GLenum type) {
    const GLuint name = make_name(shader_objects());
    object_at(shader_objects(), name)->type = type;
    return name;
}

void glShaderSource(GLuint shader, GLsizei count, const GLchar* const* strings, const GLint* lengths) {
    ShaderObject* const object = object_at(shader_objects(), shader);
    if (object == nullptr) {
        return;
    }
    object->source.clear();
    for (GLsizei i = 0; i < count; ++i) {
        if (strings[i] == nullptr) {
            continue;
        }
        object->source.append(
            strings[i], lengths != nullptr && lengths[i] >= 0 ? static_cast<std::size_t>(lengths[i])
                                                              : std::strlen(strings[i])
        );
    }
}

void glCompileShader(GLuint) {}

void glGetShaderiv(GLuint, GLenum pname, GLint* params) {
    if (pname == GL_COMPILE_STATUS && params != nullptr) {
        *params = GL_TRUE;
    }
}

void glGetShaderInfoLog(GLuint, GLsizei size, GLsizei* length, GLchar* log) {
    if (length != nullptr) {
        *length = 0;
    }
    if (log != nullptr && size > 0) {
        log[0] = '\0';
    }
}

void glDeleteShader(GLuint shader) {
    if (ShaderObject* const object = object_at(shader_objects(), shader); object != nullptr) {
        *object = ShaderObject{};
    }
}

GLuint glCreateProgram() {
    return make_name(program_objects());
}

void glAttachShader(GLuint program, GLuint shader) {
    ProgramObject* const object = object_at(program_objects(), program);
    if (object != nullptr) {
        object->shaders.push_back(shader);
    }
}

void glBindAttribLocation(GLuint, GLuint, const GLchar*) {}

void glLinkProgram(GLuint program_name) {
    ProgramObject* const program = object_at(program_objects(), program_name);
    if (program == nullptr) {
        return;
    }

#if defined(OPENRAC_VK_GL_GLSLANG)
    // The build's GLSL compiler, registered at the first link: a program is linked before any
    // Vulkan command, so the context is not made yet.
    static const bool compiler_set = [] {
        if (compiler() == nullptr) {
            openrac::vk_gl::use_glslang();
            openrac::log::info("vk gl: GLSL compiled at run time");
        }
#if defined(__XSDK__)
        // The Xenos microcode of each compiled shader is kept under the game's folder.
        v4x_set_shader_cache(".");
#endif
        return true;
    }();
    (void)compiler_set;
#endif

    // The stages' text.
    std::string vertex_glsl;
    std::string fragment_glsl;
    for (const unsigned shader : program->shaders) {
        const ShaderObject* const object = object_at(shader_objects(), shader);
        if (object == nullptr) {
            continue;
        }
        if (object->type == GL_VERTEX_SHADER) {
            vertex_glsl = object->source;
        } else if (object->type == GL_FRAGMENT_SHADER) {
            fragment_glsl = object->source;
        }
    }
    if (vertex_glsl.empty() || fragment_glsl.empty()) {
        openrac::log::warn("vk gl: a program needs a vertex and a fragment shader; it draws nothing");
        return;
    }

    // The program's uniforms and its stages' SPIR-V: compiled from the GLSL when the build has a
    // compiler, else the registered pair's.
    std::vector<UniformSlot> uniforms;
    std::vector<std::uint32_t> vertex_spirv;
    std::vector<std::uint32_t> fragment_spirv;
    if (compiler() != nullptr) {
        const std::map<std::string, Declared> linked =
            link_uniforms(declarations(vertex_glsl), declarations(fragment_glsl));
        std::uint32_t needed = 0;
        for (const auto& [name, declared] : linked) {
            uniforms.push_back({name, declared.sampler, declared.binding, declared.offset,
                                 value_type(declared.type).starts_with("float")
                                     || value_type(declared.type).starts_with("vec")});
            if (!declared.sampler) {
                needed = std::max(needed, declared.offset + declared.size);
            }
        }
        // The pipeline layout's push constant range: what the uniforms use, 16 bytes at a time,
        // and no more than the Xenos takes.
        program->values_bytes = (needed + 15) / 16 * 16;
        program->values.assign(program->values_bytes, 0);
        const std::string vertex_source = vulkan_source(vertex_glsl, linked, true);
        const std::string fragment_source = vulkan_source(fragment_glsl, linked, false);
        // Each program's dump is numbered, in the order the renderer links them.
        static int dumped = 0;
        const std::string dump_name = std::getenv("OPENRAC_VK_GL_DUMP") != nullptr
            ? std::string(std::getenv("OPENRAC_VK_GL_DUMP")) + "-" + std::to_string(++dumped)
            : std::string();
        if (!dump_name.empty()) {
            if (std::FILE* const file = std::fopen((dump_name + "-vertex.glsl").c_str(), "wb")) {
                std::fwrite(vertex_source.data(), 1, vertex_source.size(), file);
                std::fclose(file);
            }
            if (std::FILE* const file = std::fopen((dump_name + "-fragment.glsl").c_str(), "wb")) {
                std::fwrite(fragment_source.data(), 1, fragment_source.size(), file);
                std::fclose(file);
            }
        }
        std::string log;
        if (!compiler()(
                vertex_source.c_str(), fragment_source.c_str(), &vertex_spirv, &fragment_spirv,
                &log
            )) {
            openrac::log::warn("vk gl: the GLSL did not compile: {}", log);
            return;
        }
        // OPENRAC_VK_GL_DUMP=NAME also keeps both stages' SPIR-V in NAME-vertex.spv and
        // NAME-fragment.spv, to check them with the xsdk's xsc (a refused one says which id).
        if (!dump_name.empty()) {
            const auto write = [](const std::string& path, const std::vector<std::uint32_t>& words) {
                std::FILE* const file = std::fopen(path.c_str(), "wb");
                if (file != nullptr) {
                    std::fwrite(words.data(), sizeof(std::uint32_t), words.size(), file);
                    std::fclose(file);
                }
            };
            write(dump_name + "-vertex.spv", vertex_spirv);
            write(dump_name + "-fragment.spv", fragment_spirv);
        }

    } else {
        const Registered* found = nullptr;
        for (const Registered& entry : registered()) {
            if (entry.vertex_source == vertex_glsl && entry.fragment_source == fragment_glsl) {
                found = &entry;
                break;
            }
        }
        if (found == nullptr) {
            openrac::log::warn(
                "vk gl: no compiler and no SPIR-V registered for this program's GLSL; it draws nothing"
            );
            return;
        }
        uniforms = found->uniforms;
        vertex_spirv = found->vertex;
        fragment_spirv = found->fragment;
    }
    if (!flush() || !begin()) {
        return;
    }

    // The shader modules.
    const VkShaderModuleCreateInfo vertex_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = vertex_spirv.size() * sizeof(std::uint32_t),
        .pCode = vertex_spirv.data(),
    };
    const VkShaderModuleCreateInfo fragment_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = fragment_spirv.size() * sizeof(std::uint32_t),
        .pCode = fragment_spirv.data(),
    };
    if (!ok("vkCreateShaderModule", vkCreateShaderModule(screen().device, &vertex_info, nullptr, &program->vertex))
        || !ok(
            "vkCreateShaderModule",
            vkCreateShaderModule(screen().device, &fragment_info, nullptr, &program->fragment)
        )) {
        return;
    }

    // One combined image sampler for each sampler binding the program's uniforms name.
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    std::vector<std::uint32_t> seen;
    for (const UniformSlot& uniform : uniforms) {
        if (!uniform.sampler || std::find(seen.begin(), seen.end(), uniform.binding) != seen.end()) {
            continue;
        }
        seen.push_back(uniform.binding);
        bindings.push_back({uniform.binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                            VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    }
    // The values' uniform buffer, at the binding after the samplers.
    program->values_binding = static_cast<std::uint32_t>(bindings.size());
    bindings.push_back({program->values_binding,
                        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    const VkDescriptorSetLayoutCreateInfo set_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = static_cast<std::uint32_t>(bindings.size()),
        .pBindings = bindings.data(),
    };
    if (!ok(
            "vkCreateDescriptorSetLayout",
            vkCreateDescriptorSetLayout(screen().device, &set_info, nullptr, &program->set_layout)
        )) {
        return;
    }
    const VkPipelineLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &program->set_layout,
    };
    if (!ok(
            "vkCreatePipelineLayout",
            vkCreatePipelineLayout(screen().device, &layout_info, nullptr, &program->layout)
        )) {
        return;
    }

    // The values' buffer: host visible, written at each draw.
    if (program->values_bytes != 0) {
        const VkBufferCreateInfo buffer = {
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = program->values_bytes,
            .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        };
        if (!ok("vkCreateBuffer", vkCreateBuffer(screen().device, &buffer, nullptr, &program->values_buffer))) {
            return;
        }
        VkMemoryRequirements requirements;
        vkGetBufferMemoryRequirements(screen().device, program->values_buffer, &requirements);
        const VkMemoryAllocateInfo allocate = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = requirements.size,
            .memoryTypeIndex = memory_type(
                requirements.memoryTypeBits,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
            ),
        };
        if (!ok("vkAllocateMemory", vkAllocateMemory(screen().device, &allocate, nullptr, &program->values_memory))
            || !ok("vkBindBufferMemory",
                   vkBindBufferMemory(screen().device, program->values_buffer, program->values_memory, 0))
            || !ok("vkMapMemory",
                   vkMapMemory(screen().device, program->values_memory, 0, VK_WHOLE_SIZE, 0,
                               &program->values_mapped))) {
            return;
        }
    }

    // The descriptor pool and set the samplers and the values are written into.
    if (!bindings.empty()) {
        const VkDescriptorPoolSize sizes[2] = {
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, static_cast<std::uint32_t>(bindings.size())},
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
        };
        const VkDescriptorPoolCreateInfo pool_info = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = 1,
            .poolSizeCount = 2,
            .pPoolSizes = sizes,
        };
        if (!ok(
                "vkCreateDescriptorPool",
                vkCreateDescriptorPool(screen().device, &pool_info, nullptr, &program->pool)
            )) {
            return;
        }
        const VkDescriptorSetAllocateInfo allocate = {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = program->pool,
            .descriptorSetCount = 1,
            .pSetLayouts = &program->set_layout,
        };
        if (!ok(
                "vkAllocateDescriptorSets",
                vkAllocateDescriptorSets(screen().device, &allocate, &program->set)
            )) {
            return;
        }

        // The values' buffer is the same every draw: it is described once.
        if (program->values_buffer != VK_NULL_HANDLE) {
            const VkDescriptorBufferInfo values = {program->values_buffer, 0, VK_WHOLE_SIZE};
            const VkWriteDescriptorSet write = {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = program->set,
                .dstBinding = program->values_binding,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .pBufferInfo = &values,
            };
            vkUpdateDescriptorSets(screen().device, 1, &write, 0, nullptr);
        }
    }
    program->uniforms = uniforms;
    program->linked = true;
    (void)flush();
}

void glGetProgramiv(GLuint program, GLenum pname, GLint* params) {
    const ProgramObject* const object = object_at(program_objects(), program);
    if (params == nullptr) {
        return;
    }
    if (pname == GL_LINK_STATUS) {
        *params = object != nullptr && object->linked ? GL_TRUE : GL_FALSE;
    } else if (pname == GL_INFO_LOG_LENGTH) {
        *params = 0;
    }
}

void glGetProgramInfoLog(GLuint, GLsizei size, GLsizei* length, GLchar* log) {
    if (length != nullptr) {
        *length = 0;
    }
    if (log != nullptr && size > 0) {
        log[0] = '\0';
    }
}

void glDeleteProgram(GLuint program) {
    if (ProgramObject* const object = object_at(program_objects(), program); object != nullptr) {
        *object = ProgramObject{};
    }
}

void glUseProgram(GLuint program) {
    state().bound_program = program;
}

GLint glGetUniformLocation(GLuint program, const GLchar* name) {
    const ProgramObject* const object = object_at(program_objects(), program);
    if (object == nullptr || name == nullptr) {
        return -1;
    }
    for (std::size_t i = 0; i < object->uniforms.size(); ++i) {
        if (object->uniforms[i].name == name) {
            return static_cast<GLint>(i);
        }
    }
    return -1;
}

// Writes `value` at the uniform's push offset, if it is a value.
void write_uniform(GLint location, const float* value, std::size_t floats) {
    ProgramObject* const program = object_at(program_objects(), state().bound_program);
    if (program == nullptr || location < 0 || static_cast<std::size_t>(location) >= program->uniforms.size()) {
        return;
    }
    const UniformSlot& slot = program->uniforms[static_cast<std::size_t>(location)];
    if (slot.sampler || slot.offset + floats * sizeof(float) > program->values.size()) {
        return;
    }
    std::memcpy(program->values.data() + slot.offset, value, floats * sizeof(float));
}

void glUniform1i(GLint location, GLint value) {
    ProgramObject* const program = object_at(program_objects(), state().bound_program);
    if (program == nullptr || location < 0 || static_cast<std::size_t>(location) >= program->uniforms.size()) {
        return;
    }
    const UniformSlot& slot = program->uniforms[static_cast<std::size_t>(location)];
    if (slot.sampler) {
        program->sampler_units[slot.binding % kMaxTextureUnits] = value;
    } else if (slot.as_float && slot.offset + sizeof(float) <= program->values.size()) {
        const float as_float = static_cast<float>(value);
        std::memcpy(program->values.data() + slot.offset, &as_float, sizeof as_float);
    } else if (slot.offset + sizeof value <= program->values.size()) {
        std::memcpy(program->values.data() + slot.offset, &value, sizeof value);
    }
}

void glUniform1ui(GLint location, GLuint value) {
    glUniform1i(location, static_cast<GLint>(value));
}

void glUniform1f(GLint location, GLfloat value) {
    write_uniform(location, &value, 1);
}

void glUniform2f(GLint location, GLfloat x, GLfloat y) {
    const float values[2] = {x, y};
    write_uniform(location, values, 2);
}

void glUniform3f(GLint location, GLfloat x, GLfloat y, GLfloat z) {
    const float values[3] = {x, y, z};
    write_uniform(location, values, 3);
}

void glUniform4f(GLint location, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
    const float values[4] = {x, y, z, w};
    write_uniform(location, values, 4);
}

void glUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    write_uniform(location, value, static_cast<std::size_t>(count) * 4);
}

void glUniformMatrix4fv(GLint location, GLsizei count, GLboolean, const GLfloat* value) {
    write_uniform(location, value, static_cast<std::size_t>(count) * 16);
}

// ---- drawing ----

// The part every draw shares: the pass begun, the pipeline bound, the vertex buffers, the
// samplers and the push constants set. The pipeline is null when nothing can be drawn.
struct DrawSetup {
    VkPipeline pipeline = VK_NULL_HANDLE;
};

DrawSetup prepare_draw(GLenum mode) {
    State& st = state();
    const Target target = target_of(st.draw_framebuffer);
    if (target.pass == VK_NULL_HANDLE || !begin_pass(target.pass, target.framebuffer, target.width, target.height)) {
        return {};
    }
    const VkPrimitiveTopology topology = mode == GL_TRIANGLE_STRIP ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP
        : mode == GL_TRIANGLE_FAN                                 ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN
        : mode == GL_LINES                                        ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
        : mode == GL_POINTS                                       ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST
                                                                  : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkPipeline pipeline = pipeline_for(target.pass, topology);
    if (pipeline == VK_NULL_HANDLE) {
        openrac::log::warn("vk gl: no pipeline for this draw");
        return {};
    }
    ProgramObject* const program = object_at(program_objects(), st.bound_program);
    if (program == nullptr) {
        return {};
    }

    // The viewport and scissor as GL set them, in Vulkan's coordinates (the y flip of GL's NDC is
    // in the vertex shader: vulkan4xenon's scissor takes no negative viewport height).
    const VkViewport viewport = {
        static_cast<float>(st.viewport[0]),
        static_cast<float>(st.height - st.viewport[1] - st.viewport[3]),
        static_cast<float>(st.viewport[2]),
        static_cast<float>(st.viewport[3]),
        0.0f,
        1.0f,
    };
    const VkRect2D scissor = st.scissor_test
        ? VkRect2D{{st.scissor_box[0], st.scissor_box[1]},
                   {static_cast<std::uint32_t>(st.scissor_box[2]),
                    static_cast<std::uint32_t>(st.scissor_box[3])}}
        : VkRect2D{{0, 0}, {static_cast<std::uint32_t>(st.width), static_cast<std::uint32_t>(st.height)}};
    vkCmdSetViewport(screen().commands, 0, 1, &viewport);
    vkCmdSetScissor(screen().commands, 0, 1, &scissor);
    vkCmdBindPipeline(screen().commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    // The vertex buffers, each attribute's own.
    const VertexArrayObject* const vao = object_at(vertex_arrays(), st.current_vertex_array);
    std::array<VkBuffer, kMaxAttributes> bound{};
    std::uint32_t bound_count = 0;
    std::array<VkDeviceSize, kMaxAttributes> offsets{};
    if (vao != nullptr) {
        for (const AttribPointer& attrib : vao->attributes) {
            if (!attrib.enabled) {
                continue;
            }
            const BufferObject* const buffer = object_at(buffers(), attrib.buffer);
            if (buffer == nullptr || buffer->buffer == VK_NULL_HANDLE) {
                continue;
            }
            bound[bound_count] = buffer->buffer;
            offsets[bound_count] = static_cast<VkDeviceSize>(attrib.offset);
            ++bound_count;
        }
    }
    if (bound_count != 0) {
        vkCmdBindVertexBuffers(screen().commands, 0, bound_count, bound.data(), offsets.data());
    }

    // The samplers: each binding reads its unit's texture.
    if (program->set != VK_NULL_HANDLE) {
        std::vector<VkDescriptorImageInfo> images;
        std::vector<VkWriteDescriptorSet> writes;
        images.reserve(program->uniforms.size());
        writes.reserve(program->uniforms.size());
        for (const UniformSlot& uniform : program->uniforms) {
            if (!uniform.sampler) {
                continue;
            }
            const int unit = program->sampler_units[uniform.binding % kMaxTextureUnits];
            const TextureObject* const texture =
                object_at(textures(), state().bound_textures[static_cast<std::size_t>(unit)]);
            if (texture == nullptr || texture->view == VK_NULL_HANDLE) {
                continue;
            }
            images.push_back({sampler_for(*texture), texture->view, texture->layout});
            writes.push_back({
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = program->set,
                .dstBinding = uniform.binding,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo = &images.back(),
            });
        }
        if (!writes.empty()) {
            vkUpdateDescriptorSets(screen().device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
            vkCmdBindDescriptorSets(
                screen().commands, VK_PIPELINE_BIND_POINT_GRAPHICS, program->layout, 0, 1, &program->set, 0, nullptr
            );
        }
    }
    // The values to the buffer the shader reads (host coherent: the submit drains the writes).
    if (program->values_mapped != nullptr && !program->values.empty()) {
        std::memcpy(program->values_mapped, program->values.data(), program->values.size());
    }
    return {pipeline};
}

void glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if (count <= 0) {
        return;
    }
    if (prepare_draw(mode).pipeline == VK_NULL_HANDLE) {
        return;
    }
    vkCmdDraw(screen().commands, static_cast<std::uint32_t>(count), 1, static_cast<std::uint32_t>(first), 0);
}

void glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instances) {
    (void)instances;
    glDrawArrays(mode, first, count);
}

// The indices from the vertex array's element buffer, `indices` bytes into it.
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (count <= 0) {
        return;
    }
    if (prepare_draw(mode).pipeline == VK_NULL_HANDLE) {
        return;
    }
    const VertexArrayObject* const vao = object_at(vertex_arrays(), state().current_vertex_array);
    const BufferObject* const element =
        vao != nullptr ? object_at(buffers(), vao->element_buffer) : nullptr;
    if (element == nullptr || element->buffer == VK_NULL_HANDLE) {
        return;
    }
    const VkIndexType index_type = type == GL_UNSIGNED_SHORT ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;
    vkCmdBindIndexBuffer(
        screen().commands, element->buffer, static_cast<VkDeviceSize>(reinterpret_cast<std::uintptr_t>(indices)),
        index_type
    );
    vkCmdDrawIndexed(screen().commands, static_cast<std::uint32_t>(count), 1, 0, 0, 0);
}

void glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instances) {
    (void)instances;
    glDrawElements(mode, count, type, indices);
}

// ---- reading back ----

void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels) {
    State& st = state();
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return;
    }
    const Target target = target_of(st.read_framebuffer);
    if (target.colour == VK_NULL_HANDLE || !flush() || !begin()) {
        return;
    }

    // The image read from goes to TRANSFER_SRC for the copy and back to what it was.
    move(target.colour, target.colour_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    // The image into a host buffer, then its rows to GL's order (the first row at the bottom).
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(target.width) * target.height * 4;
    Screen& s = screen();
    const VkDeviceSize readback_bytes = static_cast<VkDeviceSize>(target.width) * target.height * 4;
    if (!host_buffer(&s.readback, &s.readback_memory, &s.readback_size, &s.readback_mapped, readback_bytes)) {
        return;
    }
    const VkBufferImageCopy region = {
        .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .imageExtent = {static_cast<std::uint32_t>(target.width), static_cast<std::uint32_t>(target.height), 1},
    };
    vkCmdCopyImageToBuffer(
        screen().commands, target.colour, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s.readback, 1, &region
    );
    move(target.colour, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target.colour_layout);
    (void)flush();

    {
        // A colour texel is R, G, B, A in memory, whatever the host's byte order.
        const auto* const texels = static_cast<const std::uint8_t*>(s.readback_mapped);
        auto* const out = static_cast<std::uint8_t*>(pixels);
        for (GLsizei row = 0; row < height; ++row) {
            const int source_y = target.height - 1 - (y + row);
            for (GLsizei column = 0; column < width; ++column) {
                const int source_x = x + column;
                std::uint8_t texel[4] = {0, 0, 0, 0};
                if (source_x >= 0 && source_x < target.width && source_y >= 0 && source_y < target.height) {
                    std::memcpy(
                        texel,
                        texels + (static_cast<std::size_t>(source_y) * target.width + source_x) * 4,
                        sizeof texel
                    );
                }
                // RGBA bytes, as GL's RGBA/UNSIGNED_BYTE reads them.
                if (format == GL_RGBA && type == GL_UNSIGNED_BYTE) {
                    std::memcpy(out + (static_cast<std::size_t>(row) * width + column) * 4, texel, sizeof texel);
                }
            }
        }
    }
}

void glCopyTexSubImage2D(GLenum, GLint, GLint xoff, GLint yoff, GLint x, GLint y, GLsizei width, GLsizei height) {
    State& st = state();
    if (width <= 0 || height <= 0) {
        return;
    }
    const Target target = target_of(st.read_framebuffer);
    TextureObject* const texture = object_at(textures(), state().bound_textures[state().active_unit]);
    if (target.colour == VK_NULL_HANDLE || texture == nullptr || !flush() || !begin()) {
        return;
    }
    move(target.colour, target.colour_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    move(texture->image, texture->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkImageCopy region = {
        .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .srcOffset = {x, target.height - y - height, 0},
        .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .dstOffset = {xoff, yoff, 0},
        .extent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1},
    };
    vkCmdCopyImage(
        screen().commands, target.colour, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texture->image,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region
    );
    move(target.colour, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target.colour_layout);
    move(texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    texture->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    (void)flush();
}

void glFinish() {
    (void)flush();
}

// ---- what the interface needs but the replay does not use ----

void glStencilFunc(GLenum func, GLint ref, GLuint mask) {
    state().stencil_func = func;
    state().stencil_ref = ref;
    state().stencil_value_mask = mask;
}

void glStencilOpSeparate(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass) {
    const std::size_t index = face == GL_FRONT ? 0 : 1;
    state().stencil_ops[index] = {sfail, dpfail, dppass};
}

void glStencilMask(GLuint mask) {
    state().stencil_write_mask = mask;
}

void glCullFace(GLenum mode) {
    state().cull_face = mode;
}

void glFrontFace(GLenum mode) {
    state().front_face = mode;
}

void glPixelStorei(GLenum pname, GLint param) {
    if (pname == GL_UNPACK_ALIGNMENT) {
        state().unpack_alignment = param;
    } else if (pname == GL_PACK_ALIGNMENT) {
        state().pack_alignment = param;
    }
}

void glGenerateMipmap(GLenum) {}

void glTexBuffer(GLenum, GLenum, GLuint buffer) {
    TextureObject* const texture = object_at(textures(), state().bound_textures[state().active_unit]);
    if (texture != nullptr) {
        texture->buffer_texture = buffer;
    }
}

GLuint glGetUniformBlockIndex(GLuint, const GLchar*) {
    return 0;
}

void glUniformBlockBinding(GLuint, GLuint, GLuint) {}

void glBindBufferBase(GLenum, GLuint, GLuint) {}

const GLubyte* glGetString(GLenum) {
    return reinterpret_cast<const GLubyte*>("vulkan4xenon");
}

const GLubyte* glGetStringi(GLenum, GLuint) {
    return nullptr;
}

void glGetIntegerv(GLenum pname, GLint* data) {
    if (data == nullptr) {
        return;
    }
    switch (pname) {
        case GL_MAX_TEXTURE_SIZE: *data = 4096; break;
        case GL_MAX_SAMPLES: *data = 1; break;
        case GL_VIEWPORT: std::memcpy(data, state().viewport.data(), sizeof state().viewport); break;
        default: *data = 0; break;
    }
}

void glGetFloatv(GLenum pname, GLfloat* data) {
    if (data != nullptr && pname == GL_MAX_TEXTURE_MAX_ANISOTROPY) {
        *data = 1.0f;
    }
}

GLenum glGetError() {
    return GL_NO_ERROR;
}

void glCompressedTexImage2D(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void*) {}

void glCompressedTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLsizei, const void*) {}

void glRenderbufferStorageMultisample(GLenum target, GLsizei, GLenum format, GLsizei width, GLsizei height) {
    glRenderbufferStorage(target, format, width, height);
}

void glBlitFramebuffer(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum) {}

void glPolygonMode(GLenum, GLenum) {}

void glInvalidateFramebuffer(GLenum, GLsizei, const GLenum*) {}

void glFramebufferTexture2DMultisampleEXT(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level, GLsizei) {
    glFramebufferTexture2D(target, attachment, textarget, texture, level);
}

void glRenderbufferStorageMultisampleEXT(GLenum target, GLsizei, GLenum format, GLsizei width, GLsizei height) {
    glRenderbufferStorage(target, format, width, height);
}

void glDispatchCompute(GLuint, GLuint, GLuint) {}

void glMemoryBarrier(GLbitfield) {}

void glGetProgramBinary(GLuint, GLsizei, GLsizei*, GLenum*, void*) {}

void glProgramBinary(GLuint, GLenum, const void*, GLsizei) {}

void glProgramParameteri(GLuint, GLenum, GLint) {}

void glClipControl(GLenum, GLenum) {}

}  // namespace vk_gl_gl

namespace openrac::gl {

// The GL function table: the entry points vk_gl implements point at it (vk_gl_gl), as soft_gl's
// point at gl_software. The rest stay null until a path needs them.
// NOLINTBEGIN(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables)
PFN_glEnable glEnable = &vk_gl_gl::glEnable;
PFN_glDisable glDisable = &vk_gl_gl::glDisable;
PFN_glDepthFunc glDepthFunc = &vk_gl_gl::glDepthFunc;
PFN_glDepthMask glDepthMask = &vk_gl_gl::glDepthMask;
PFN_glBlendFuncSeparate glBlendFuncSeparate = &vk_gl_gl::glBlendFuncSeparate;
PFN_glBlendEquation glBlendEquation = &vk_gl_gl::glBlendEquation;
PFN_glBlendColor glBlendColor = &vk_gl_gl::glBlendColor;
PFN_glColorMask glColorMask = &vk_gl_gl::glColorMask;
PFN_glClearColor glClearColor = &vk_gl_gl::glClearColor;
PFN_glClearDepth glClearDepth = &vk_gl_gl::glClearDepth;
PFN_glClearStencil glClearStencil = &vk_gl_gl::glClearStencil;
PFN_glViewport glViewport = &vk_gl_gl::glViewport;
PFN_glScissor glScissor = &vk_gl_gl::glScissor;
PFN_glClear glClear = &vk_gl_gl::glClear;
PFN_glGenFramebuffers glGenFramebuffers = &vk_gl_gl::glGenFramebuffers;
PFN_glDeleteFramebuffers glDeleteFramebuffers = &vk_gl_gl::glDeleteFramebuffers;
PFN_glBindFramebuffer glBindFramebuffer = &vk_gl_gl::glBindFramebuffer;
PFN_glFramebufferTexture2D glFramebufferTexture2D = &vk_gl_gl::glFramebufferTexture2D;
PFN_glFramebufferRenderbuffer glFramebufferRenderbuffer = &vk_gl_gl::glFramebufferRenderbuffer;
PFN_glCheckFramebufferStatus glCheckFramebufferStatus = &vk_gl_gl::glCheckFramebufferStatus;
PFN_glGenRenderbuffers glGenRenderbuffers = &vk_gl_gl::glGenRenderbuffers;
PFN_glDeleteRenderbuffers glDeleteRenderbuffers = &vk_gl_gl::glDeleteRenderbuffers;
PFN_glBindRenderbuffer glBindRenderbuffer = &vk_gl_gl::glBindRenderbuffer;
PFN_glRenderbufferStorage glRenderbufferStorage = &vk_gl_gl::glRenderbufferStorage;
PFN_glGenTextures glGenTextures = &vk_gl_gl::glGenTextures;
PFN_glDeleteTextures glDeleteTextures = &vk_gl_gl::glDeleteTextures;
PFN_glActiveTexture glActiveTexture = &vk_gl_gl::glActiveTexture;
PFN_glBindTexture glBindTexture = &vk_gl_gl::glBindTexture;
PFN_glTexParameteri glTexParameteri = &vk_gl_gl::glTexParameteri;
PFN_glTexParameterf glTexParameterf = &vk_gl_gl::glTexParameterf;
PFN_glTexImage2D glTexImage2D = &vk_gl_gl::glTexImage2D;
PFN_glTexSubImage2D glTexSubImage2D = &vk_gl_gl::glTexSubImage2D;
PFN_glGenSamplers glGenSamplers = &vk_gl_gl::glGenSamplers;
PFN_glDeleteSamplers glDeleteSamplers = &vk_gl_gl::glDeleteSamplers;
PFN_glBindSampler glBindSampler = &vk_gl_gl::glBindSampler;
PFN_glSamplerParameteri glSamplerParameteri = &vk_gl_gl::glSamplerParameteri;
PFN_glGenBuffers glGenBuffers = &vk_gl_gl::glGenBuffers;
PFN_glDeleteBuffers glDeleteBuffers = &vk_gl_gl::glDeleteBuffers;
PFN_glBindBuffer glBindBuffer = &vk_gl_gl::glBindBuffer;
PFN_glBufferData glBufferData = &vk_gl_gl::glBufferData;
PFN_glBufferSubData glBufferSubData = &vk_gl_gl::glBufferSubData;
PFN_glGenVertexArrays glGenVertexArrays = &vk_gl_gl::glGenVertexArrays;
PFN_glDeleteVertexArrays glDeleteVertexArrays = &vk_gl_gl::glDeleteVertexArrays;
PFN_glBindVertexArray glBindVertexArray = &vk_gl_gl::glBindVertexArray;
PFN_glEnableVertexAttribArray glEnableVertexAttribArray = &vk_gl_gl::glEnableVertexAttribArray;
PFN_glVertexAttribPointer glVertexAttribPointer = &vk_gl_gl::glVertexAttribPointer;
PFN_glVertexAttribIPointer glVertexAttribIPointer = &vk_gl_gl::glVertexAttribIPointer;
PFN_glVertexAttribDivisor glVertexAttribDivisor = &vk_gl_gl::glVertexAttribDivisor;
PFN_glCreateShader glCreateShader = &vk_gl_gl::glCreateShader;
PFN_glShaderSource glShaderSource = &vk_gl_gl::glShaderSource;
PFN_glCompileShader glCompileShader = &vk_gl_gl::glCompileShader;
PFN_glGetShaderiv glGetShaderiv = &vk_gl_gl::glGetShaderiv;
PFN_glGetShaderInfoLog glGetShaderInfoLog = &vk_gl_gl::glGetShaderInfoLog;
PFN_glDeleteShader glDeleteShader = &vk_gl_gl::glDeleteShader;
PFN_glCreateProgram glCreateProgram = &vk_gl_gl::glCreateProgram;
PFN_glAttachShader glAttachShader = &vk_gl_gl::glAttachShader;
PFN_glBindAttribLocation glBindAttribLocation = &vk_gl_gl::glBindAttribLocation;
PFN_glLinkProgram glLinkProgram = &vk_gl_gl::glLinkProgram;
PFN_glGetProgramiv glGetProgramiv = &vk_gl_gl::glGetProgramiv;
PFN_glGetProgramInfoLog glGetProgramInfoLog = &vk_gl_gl::glGetProgramInfoLog;
PFN_glDeleteProgram glDeleteProgram = &vk_gl_gl::glDeleteProgram;
PFN_glUseProgram glUseProgram = &vk_gl_gl::glUseProgram;
PFN_glGetUniformLocation glGetUniformLocation = &vk_gl_gl::glGetUniformLocation;
PFN_glUniform1i glUniform1i = &vk_gl_gl::glUniform1i;
PFN_glUniform1ui glUniform1ui = &vk_gl_gl::glUniform1ui;
PFN_glUniform1f glUniform1f = &vk_gl_gl::glUniform1f;
PFN_glUniform2f glUniform2f = &vk_gl_gl::glUniform2f;
PFN_glUniform3f glUniform3f = &vk_gl_gl::glUniform3f;
PFN_glUniform4f glUniform4f = &vk_gl_gl::glUniform4f;
PFN_glUniform4fv glUniform4fv = &vk_gl_gl::glUniform4fv;
PFN_glUniformMatrix4fv glUniformMatrix4fv = &vk_gl_gl::glUniformMatrix4fv;
PFN_glDrawArrays glDrawArrays = &vk_gl_gl::glDrawArrays;
PFN_glDrawArraysInstanced glDrawArraysInstanced = &vk_gl_gl::glDrawArraysInstanced;
PFN_glDrawElements glDrawElements = &vk_gl_gl::glDrawElements;
PFN_glDrawElementsInstanced glDrawElementsInstanced = &vk_gl_gl::glDrawElementsInstanced;
PFN_glReadPixels glReadPixels = &vk_gl_gl::glReadPixels;
PFN_glCopyTexSubImage2D glCopyTexSubImage2D = &vk_gl_gl::glCopyTexSubImage2D;
PFN_glFinish glFinish = &vk_gl_gl::glFinish;
PFN_glStencilFunc glStencilFunc = &vk_gl_gl::glStencilFunc;
PFN_glStencilOpSeparate glStencilOpSeparate = &vk_gl_gl::glStencilOpSeparate;
PFN_glStencilMask glStencilMask = &vk_gl_gl::glStencilMask;
PFN_glCullFace glCullFace = &vk_gl_gl::glCullFace;
PFN_glFrontFace glFrontFace = &vk_gl_gl::glFrontFace;
PFN_glPixelStorei glPixelStorei = &vk_gl_gl::glPixelStorei;
PFN_glGenerateMipmap glGenerateMipmap = &vk_gl_gl::glGenerateMipmap;
PFN_glTexBuffer glTexBuffer = &vk_gl_gl::glTexBuffer;
PFN_glGetUniformBlockIndex glGetUniformBlockIndex = &vk_gl_gl::glGetUniformBlockIndex;
PFN_glUniformBlockBinding glUniformBlockBinding = &vk_gl_gl::glUniformBlockBinding;
PFN_glBindBufferBase glBindBufferBase = &vk_gl_gl::glBindBufferBase;
PFN_glGetString glGetString = &vk_gl_gl::glGetString;
PFN_glGetStringi glGetStringi = &vk_gl_gl::glGetStringi;
PFN_glGetIntegerv glGetIntegerv = &vk_gl_gl::glGetIntegerv;
PFN_glGetFloatv glGetFloatv = &vk_gl_gl::glGetFloatv;
PFN_glGetError glGetError = &vk_gl_gl::glGetError;
PFN_glCompressedTexImage2D glCompressedTexImage2D = &vk_gl_gl::glCompressedTexImage2D;
PFN_glCompressedTexSubImage2D glCompressedTexSubImage2D = &vk_gl_gl::glCompressedTexSubImage2D;
PFN_glRenderbufferStorageMultisample glRenderbufferStorageMultisample = &vk_gl_gl::glRenderbufferStorageMultisample;
PFN_glBlitFramebuffer glBlitFramebuffer = &vk_gl_gl::glBlitFramebuffer;
PFN_glPolygonMode glPolygonMode = &vk_gl_gl::glPolygonMode;
PFN_glInvalidateFramebuffer glInvalidateFramebuffer = &vk_gl_gl::glInvalidateFramebuffer;
PFN_glFramebufferTexture2DMultisampleEXT glFramebufferTexture2DMultisampleEXT =
    &vk_gl_gl::glFramebufferTexture2DMultisampleEXT;
PFN_glRenderbufferStorageMultisampleEXT glRenderbufferStorageMultisampleEXT =
    &vk_gl_gl::glRenderbufferStorageMultisampleEXT;
PFN_glDispatchCompute glDispatchCompute = &vk_gl_gl::glDispatchCompute;
PFN_glMemoryBarrier glMemoryBarrier = &vk_gl_gl::glMemoryBarrier;
PFN_glGetProgramBinary glGetProgramBinary = &vk_gl_gl::glGetProgramBinary;
PFN_glProgramBinary glProgramBinary = &vk_gl_gl::glProgramBinary;
PFN_glProgramParameteri glProgramParameteri = &vk_gl_gl::glProgramParameteri;
PFN_glClipControl glClipControl = &vk_gl_gl::glClipControl;
// NOLINTEND(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables)

bool load(GetProcAddress, std::string&) {
    return true;
}

bool loaded() {
    return true;
}

Api api() {
    return Api::Desktop;
}

bool is_vulkan() {
    return true;
}

bool has_extension(const char*) {
    return false;
}

bool parallel_shader_compile() {
    return false;
}

bool enhanced_rendering_enabled() {
    return false;
}

void set_enhanced_rendering(bool) {}

}  // namespace openrac::gl

namespace openrac::vk_gl {

void set_screen(int width, int height) {
    vk_gl_detail::state().width = width;
    vk_gl_detail::state().height = height;
}

void set_glsl_compiler(GlslCompiler compiler) {
    vk_gl_detail::compiler() = compiler;
}

void register_shaders(
    const char* vertex_glsl,
    const std::uint32_t* vertex_spirv,
    std::uint32_t vertex_bytes,
    const char* fragment_glsl,
    const std::uint32_t* fragment_spirv,
    std::uint32_t fragment_bytes,
    const Uniform* uniforms,
    std::uint32_t uniform_count
) {
    vk_gl_detail::Registered entry;
    entry.vertex_source = vertex_glsl != nullptr ? vertex_glsl : "";
    entry.fragment_source = fragment_glsl != nullptr ? fragment_glsl : "";
    entry.vertex.assign(vertex_spirv, vertex_spirv + vertex_bytes / sizeof(std::uint32_t));
    entry.fragment.assign(fragment_spirv, fragment_spirv + fragment_bytes / sizeof(std::uint32_t));
    for (std::uint32_t i = 0; i < uniform_count; ++i) {
        entry.uniforms.push_back({uniforms[i].name, uniforms[i].sampler, uniforms[i].binding, uniforms[i].offset});
    }
    vk_gl_detail::registered().push_back(std::move(entry));
}

void shutdown() {
    vk_gl_detail::end_pass();
    (void)vk_gl_detail::flush();
}

bool held_bytes(HeldBytes* out) {
    if (out == nullptr) {
        return false;
    }
    out->textures = vk_gl_detail::held().textures;
    out->buffers = vk_gl_detail::held().buffers;
    out->host = vk_gl_detail::held().host;
    return true;
}

bool vulkan(Vulkan* out) {
    if (out == nullptr || !vk_gl_detail::begin()) {
        return false;
    }
    vk_gl_detail::Screen& s = vk_gl_detail::screen();
    *out = Vulkan{
        vk_gl_detail::handle_value(s.instance),
        vk_gl_detail::handle_value(s.physical),
        vk_gl_detail::handle_value(s.device),
        vk_gl_detail::handle_value(s.queue),
        s.family,
    };
    return true;
}

bool screen_picture(
    unsigned long long* image,
    unsigned long long* view,
    int* layout,
    int* width,
    int* height
) {
    vk_gl_detail::Screen& s = vk_gl_detail::screen();
    if (!s.made) {
        return false;
    }
    if (image != nullptr) {
        *image = vk_gl_detail::handle_value(s.colour);
    }
    if (view != nullptr) {
        *view = vk_gl_detail::handle_value(s.colour_view);
    }
    if (layout != nullptr) {
        // What the presenter reads it in, after screen_sample(true).
        *layout = static_cast<int>(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    if (width != nullptr) {
        *width = vk_gl_detail::state().width;
    }
    if (height != nullptr) {
        *height = vk_gl_detail::state().height;
    }
    return true;
}

bool screen_sample(bool for_sampling) {
    vk_gl_detail::Screen& s = vk_gl_detail::screen();
    if (!s.made || !vk_gl_detail::flush() || !vk_gl_detail::begin()) {
        return false;
    }
    if (for_sampling) {
        vk_gl_detail::move(
            s.colour, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        );
    } else {
        vk_gl_detail::move(
            s.colour, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
        );
    }
    return vk_gl_detail::flush();
}

}  // namespace openrac::vk_gl
