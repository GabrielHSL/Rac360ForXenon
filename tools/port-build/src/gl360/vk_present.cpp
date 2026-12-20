// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The GPU present of the 360 replay (ADR-013): the display's swapchain through Vulkan
// (vulkan4xenon), and the replay's picture drawn on it as a texture by the Xenos. The picture is
// scaled and centred by the GPU - the hardware scale that replaces scale_into's pass over the PPE.
// The swapchain is made of xsdk_present's front buffers, so in this mode the replay owns the
// display and the platform's Display is not opened.

#include "vk_present.h"

#include <cstddef>
#include <cstring>

#include <vulkan/vulkan.h>

#include "common/log.h"
#include "present_shaders.h"
#include "soft_scale.h"
#include "vulkan4xenon.h"

namespace openrac::replay {
namespace {

// The display's size, the one xsdk_present gives the port's display (720p).
constexpr std::uint32_t kWidth = 1280;
constexpr std::uint32_t kHeight = 720;
constexpr std::uint32_t kMaxImages = 4;

// The picture's quad: a position in clip space, then its texture coordinates.
constexpr std::uint32_t kVertexFloats = 6;
constexpr std::uint32_t kVertexBytes = kVertexFloats * sizeof(float);
constexpr std::uint32_t kQuadVertices = 6;
constexpr std::uint32_t kUvOffsetBytes = 4 * sizeof(float);

// Reverts the extension arrays hack
// The display's surface and swapchain are extensions of the instance and device the raster made
// (vk_gl.cpp enables them on the console).


// Two triangles over clip space, Vulkan's y down: texture (0, 0) at the top left, where the
// picture's first row is its top.
const float kQuad[kQuadVertices][kVertexFloats] = {
    {-1.0f, -1.0f, 0.0f, 1.0f, 0.0f, 0.0f},
    {1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f},
    {-1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f},
    {1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f},
    {1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f},
    {-1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f},
};

// Everything the GPU present keeps open.
struct Present {
    bool up = false;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::uint32_t image_count = 0;
    VkImage images[kMaxImages] = {};
    VkImageView views[kMaxImages] = {};
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffers[kMaxImages] = {};
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    VkFence done = VK_NULL_HANDLE;  // the frame is drawn
    // The picture: a texture the frame is written into each tick, its staging words, and the
    // quad drawn over the display with it.
    VkImage texture = VK_NULL_HANDLE;
    VkDeviceMemory texture_memory = VK_NULL_HANDLE;
    VkImageView texture_view = VK_NULL_HANDLE;
    VkImageLayout texture_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    std::uint32_t texture_width = 0;
    std::uint32_t texture_height = 0;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory = VK_NULL_HANDLE;
    void* staging_mapped = nullptr;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    VkDescriptorSet descriptor = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkBuffer quad = VK_NULL_HANDLE;
    VkDeviceMemory quad_memory = VK_NULL_HANDLE;
};

Present& present() {
    static Present p;
    return p;
}

bool ok(const char* call, VkResult result) {
    if (result == VK_SUCCESS) {
        return true;
    }
    log::warn("gpu present: {} returned {}", call, static_cast<int>(result));
    return false;
}

// A Vulkan handle from the value vk_gl passes between modules: the headers make
// non-dispatchable handles a 64-bit integer or, on a 32-bit target, a pointer.
template <typename T>
T from_handle(unsigned long long value) {
    if constexpr (std::is_pointer_v<T>) {
        return reinterpret_cast<T>(static_cast<std::uintptr_t>(value));
    } else {
        return static_cast<T>(value);
    }
}

// The display's surface, from the one mode of its one plane (VK_KHR_display).
bool make_surface(Present& p) {
    std::uint32_t count = 1;
    VkDisplayPropertiesKHR display{};
    if (!ok(
            "vkGetPhysicalDeviceDisplayPropertiesKHR",
            vkGetPhysicalDeviceDisplayPropertiesKHR(p.physical, &count, &display)
        )) {
        return false;
    }
    count = 1;
    VkDisplayModePropertiesKHR mode{};
    if (!ok(
            "vkGetDisplayModePropertiesKHR",
            vkGetDisplayModePropertiesKHR(p.physical, display.display, &count, &mode)
        )) {
        return false;
    }
    const VkDisplaySurfaceCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR,
        .displayMode = mode.displayMode,
        .planeIndex = 0,
        .transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR,
        .imageExtent = mode.parameters.visibleRegion,
    };
    return ok(
        "vkCreateDisplayPlaneSurfaceKHR",
        vkCreateDisplayPlaneSurfaceKHR(p.instance, &info, nullptr, &p.surface)
    );
}

// The swapchain of the display's images and their views. It opens xsdk_present: from here the
// display is the swapchain's.
bool make_swapchain(Present& p) {
    const VkSwapchainCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = p.surface,
        .minImageCount = 3,
        .imageFormat = VK_FORMAT_B8G8R8A8_UNORM,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = {kWidth, kHeight},
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE,
    };
    if (!ok("vkCreateSwapchainKHR", vkCreateSwapchainKHR(p.device, &info, nullptr, &p.swapchain))) {
        return false;
    }
    p.image_count = kMaxImages;
    if (!ok(
            "vkGetSwapchainImagesKHR",
            vkGetSwapchainImagesKHR(p.device, p.swapchain, &p.image_count, p.images)
        )) {
        return false;
    }
    for (std::uint32_t i = 0; i < p.image_count; ++i) {
        const VkImageViewCreateInfo view = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = p.images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = VK_FORMAT_B8G8R8A8_UNORM,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
        };
        if (!ok("vkCreateImageView", vkCreateImageView(p.device, &view, nullptr, &p.views[i]))) {
            return false;
        }
    }
    return true;
}

// The pass every frame runs: the display cleared black, the picture drawn over it, then shown.
bool make_pass(Present& p) {
    const VkAttachmentDescription colour = {
        .format = VK_FORMAT_B8G8R8A8_UNORM,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    };
    const VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &reference,
    };
    const VkRenderPassCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &colour,
        .subpassCount = 1,
        .pSubpasses = &subpass,
    };
    if (!ok("vkCreateRenderPass", vkCreateRenderPass(p.device, &info, nullptr, &p.pass))) {
        return false;
    }
    for (std::uint32_t i = 0; i < p.image_count; ++i) {
        const VkFramebufferCreateInfo frame = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass = p.pass,
            .attachmentCount = 1,
            .pAttachments = &p.views[i],
            .width = kWidth,
            .height = kHeight,
            .layers = 1,
        };
        if (!ok("vkCreateFramebuffer", vkCreateFramebuffer(p.device, &frame, nullptr, &p.framebuffers[i]))) {
            return false;
        }
    }
    return true;
}

// The pipeline drawing the picture: the quad's vertices, its texture, and the display's rect as
// the dynamic viewport (the picture keeps its shape, the sides stay the clear's black).
bool make_pipeline(Present& p) {
    const VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
    };
    const VkDescriptorSetLayoutCreateInfo set_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &binding,
    };
    if (!ok(
            "vkCreateDescriptorSetLayout",
            vkCreateDescriptorSetLayout(p.device, &set_info, nullptr, &p.set_layout)
        )) {
        return false;
    }
    const VkPipelineLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &p.set_layout,
    };
    if (!ok(
            "vkCreatePipelineLayout",
            vkCreatePipelineLayout(p.device, &layout_info, nullptr, &p.pipeline_layout)
        )) {
        return false;
    }

    // The shaders: the bundle's SPIR-V, which vulkan4xenon compiles to Xenos microcode (kept in its
    // cache under the game folder).
    VkShaderModule vertex = VK_NULL_HANDLE;
    VkShaderModule fragment = VK_NULL_HANDLE;
    const VkShaderModuleCreateInfo vertex_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = shaders::PRESENT_VERT_BYTES,
        .pCode = shaders::present_vert,
    };
    const VkShaderModuleCreateInfo fragment_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = shaders::PRESENT_FRAG_BYTES,
        .pCode = shaders::present_frag,
    };
    if (!ok("vkCreateShaderModule", vkCreateShaderModule(p.device, &vertex_info, nullptr, &vertex))) {
        return false;
    }
    if (!ok(
            "vkCreateShaderModule",
            vkCreateShaderModule(p.device, &fragment_info, nullptr, &fragment)
        )) {
        vkDestroyShaderModule(p.device, vertex, nullptr);
        return false;
    }

    const VkVertexInputBindingDescription vertex_binding = {
        0, kVertexBytes, VK_VERTEX_INPUT_RATE_VERTEX
    };
    const VkVertexInputAttributeDescription attributes[] = {
        {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32A32_SFLOAT, .offset = 0},
        {.location = 1,
         .binding = 0,
         .format = VK_FORMAT_R32G32_SFLOAT,
         .offset = kUvOffsetBytes},
    };
    const VkPipelineVertexInputStateCreateInfo input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &vertex_binding,
        .vertexAttributeDescriptionCount = 2,
        .pVertexAttributeDescriptions = attributes,
    };
    const VkPipelineInputAssemblyStateCreateInfo triangles = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    const VkViewport viewport = {0.0f, 0.0f, static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 1.0f};
    const VkRect2D scissor = {{0, 0}, {kWidth, kHeight}};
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
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    const VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineColorBlendAttachmentState opaque = {
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
            | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    const VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &opaque,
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
         .module = vertex,
         .pName = "main"},
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = fragment,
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
        .pColorBlendState = &blend,
        .pDynamicState = &dynamic,
        .layout = p.pipeline_layout,
        .renderPass = p.pass,
    };
    const bool made = ok(
        "vkCreateGraphicsPipelines",
        vkCreateGraphicsPipelines(p.device, VK_NULL_HANDLE, 1, &info, nullptr, &p.pipeline)
    );
    vkDestroyShaderModule(p.device, fragment, nullptr);
    vkDestroyShaderModule(p.device, vertex, nullptr);
    if (!made) {
        return false;
    }

    // The quad's six vertices, as the vertex shader reads them.
    const VkBufferCreateInfo buffer = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sizeof kQuad,
        .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
    };
    if (!ok("vkCreateBuffer", vkCreateBuffer(p.device, &buffer, nullptr, &p.quad))) {
        return false;
    }
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(p.device, p.quad, &requirements);
    const VkMemoryAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
    };
    if (!ok("vkAllocateMemory", vkAllocateMemory(p.device, &allocate, nullptr, &p.quad_memory))
        || !ok("vkBindBufferMemory", vkBindBufferMemory(p.device, p.quad, p.quad_memory, 0))) {
        return false;
    }
    void* mapped = nullptr;
    if (!ok("vkMapMemory", vkMapMemory(p.device, p.quad_memory, 0, VK_WHOLE_SIZE, 0, &mapped))) {
        return false;
    }
    std::memcpy(mapped, kQuad, sizeof kQuad);
    vkUnmapMemory(p.device, p.quad_memory);

    // The picture is sampled at its texel centres, filtered as the display scales it.
    const VkSamplerCreateInfo sampler = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    if (!ok("vkCreateSampler", vkCreateSampler(p.device, &sampler, nullptr, &p.sampler))) {
        return false;
    }
    const VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    const VkDescriptorPoolCreateInfo pool = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &size,
    };
    if (!ok(
            "vkCreateDescriptorPool",
            vkCreateDescriptorPool(p.device, &pool, nullptr, &p.descriptor_pool)
        )) {
        return false;
    }
    const VkDescriptorSetAllocateInfo descriptor = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = p.descriptor_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &p.set_layout,
    };
    return ok(
        "vkAllocateDescriptorSets",
        vkAllocateDescriptorSets(p.device, &descriptor, &p.descriptor)
    );
}

// The picture's texture, its staging words and the descriptor reading them: made again when the
// picture's size changes (the replay's frame and a movie's differ).
bool make_texture(Present& p, int width, int height) {
    if (p.texture != VK_NULL_HANDLE && p.texture_width == static_cast<std::uint32_t>(width)
        && p.texture_height == static_cast<std::uint32_t>(height)) {
        return true;
    }

    // Nothing may read what is replaced.
    if (!ok("vkDeviceWaitIdle", vkDeviceWaitIdle(p.device))) {
        return false;
    }
    if (p.staging_mapped != nullptr) {
        vkUnmapMemory(p.device, p.staging_memory);
        p.staging_mapped = nullptr;
    }
    vkDestroyBuffer(p.device, p.staging, nullptr);
    vkFreeMemory(p.device, p.staging_memory, nullptr);
    p.staging = VK_NULL_HANDLE;
    p.staging_memory = VK_NULL_HANDLE;
    vkDestroyImageView(p.device, p.texture_view, nullptr);
    vkDestroyImage(p.device, p.texture, nullptr);
    vkFreeMemory(p.device, p.texture_memory, nullptr);
    p.texture_view = VK_NULL_HANDLE;
    p.texture = VK_NULL_HANDLE;
    p.texture_memory = VK_NULL_HANDLE;
    p.texture_layout = VK_IMAGE_LAYOUT_UNDEFINED;

    const VkImageCreateInfo image = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (!ok("vkCreateImage", vkCreateImage(p.device, &image, nullptr, &p.texture))) {
        return false;
    }
    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(p.device, p.texture, &requirements);
    const VkMemoryAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
    };
    if (!ok("vkAllocateMemory", vkAllocateMemory(p.device, &allocate, nullptr, &p.texture_memory))
        || !ok("vkBindImageMemory", vkBindImageMemory(p.device, p.texture, p.texture_memory, 0))) {
        return false;
    }
    const VkImageViewCreateInfo view = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = p.texture,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    if (!ok("vkCreateImageView", vkCreateImageView(p.device, &view, nullptr, &p.texture_view))) {
        return false;
    }

    // The picture's bytes, written by the CPU each frame: a texel is R, G, B, A.
    const VkDeviceSize bytes =
        static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * 4;
    const VkBufferCreateInfo buffer = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = bytes,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
    };
    if (!ok("vkCreateBuffer", vkCreateBuffer(p.device, &buffer, nullptr, &p.staging))) {
        return false;
    }
    vkGetBufferMemoryRequirements(p.device, p.staging, &requirements);
    const VkMemoryAllocateInfo staging = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
    };
    if (!ok("vkAllocateMemory", vkAllocateMemory(p.device, &staging, nullptr, &p.staging_memory))
        || !ok("vkBindBufferMemory", vkBindBufferMemory(p.device, p.staging, p.staging_memory, 0))
        || !ok(
            "vkMapMemory",
            vkMapMemory(p.device, p.staging_memory, 0, VK_WHOLE_SIZE, 0, &p.staging_mapped)
        )) {
        return false;
    }

    p.texture_width = static_cast<std::uint32_t>(width);
    p.texture_height = static_cast<std::uint32_t>(height);
    const VkDescriptorImageInfo picture = {
        p.sampler, p.texture_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    const VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = p.descriptor,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &picture,
    };
    vkUpdateDescriptorSets(p.device, 1, &write, 0, nullptr);
    return true;
}

// A layout change of the picture's texture (the replay is in order, so only the layout matters).
void move_texture(
    VkCommandBuffer commands, VkImage texture, VkImageLayout from, VkImageLayout to
) {
    const VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = from == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
            ? VK_ACCESS_TRANSFER_WRITE_BIT
            : from == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ? VK_ACCESS_SHADER_READ_BIT : 0,
        .dstAccessMask = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
            ? VK_ACCESS_TRANSFER_WRITE_BIT
            : VK_ACCESS_SHADER_READ_BIT,
        .oldLayout = from,
        .newLayout = to,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = texture,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    vkCmdPipelineBarrier(
        commands,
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

// One frame: the picture into its texture, the quad over the display, presented. False when the
// display had no free image or a call failed (the next tick draws again).
// The descriptor of the picture a draw samples: its view, and the sampler.
void write_picture(Present& p, VkImageView view, VkImageLayout layout) {
    const VkDescriptorImageInfo picture = {p.sampler, view, layout};
    const VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = p.descriptor,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &picture,
    };
    vkUpdateDescriptorSets(p.device, 1, &write, 0, nullptr);
}

// The picture's pixels into its texture, ready to be sampled: for a CPU picture (a movie); the
// raster's picture is sampled where it is.
bool upload_picture(Present& p, const std::uint32_t* pixels, int width, int height) {
    if (!make_texture(p, width, height)
        || !ok("vkResetFences", vkResetFences(p.device, 1, &p.done))
        || !ok("vkResetCommandBuffer", vkResetCommandBuffer(p.commands, 0))) {
        return false;
    }
    const VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!ok("vkBeginCommandBuffer", vkBeginCommandBuffer(p.commands, &begin))) {
        return false;
    }

    // The picture's pixels as the texture's bytes: 0xAARRGGBB becomes R, G, B, A in memory.
    auto* const texels = static_cast<std::uint8_t*>(p.staging_mapped);
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t pixel = pixels[i];
        texels[i * 4 + 0] = static_cast<std::uint8_t>(pixel >> 16);
        texels[i * 4 + 1] = static_cast<std::uint8_t>(pixel >> 8);
        texels[i * 4 + 2] = static_cast<std::uint8_t>(pixel);
        texels[i * 4 + 3] = static_cast<std::uint8_t>(pixel >> 24);
    }
    move_texture(p.commands, p.texture, p.texture_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkBufferImageCopy region = {
        .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .imageExtent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1},
    };
    vkCmdCopyBufferToImage(
        p.commands, p.staging, p.texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region
    );
    move_texture(
        p.commands, p.texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );
    p.texture_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (!ok("vkEndCommandBuffer", vkEndCommandBuffer(p.commands))) {
        return false;
    }
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &p.commands,
    };
    return ok("vkQueueSubmit", vkQueueSubmit(p.queue, 1, &submit, p.done))
        && ok("vkWaitForFences", vkWaitForFences(p.device, 1, &p.done, VK_TRUE, UINT64_MAX));
}

// The picture `view`, read in `layout`, drawn over the display at `aspect` and presented.
bool draw(Present& p, VkImageView view, VkImageLayout layout, float aspect) {
    // A free image: never waited for, as the port's tick has its own pacing (the same as the
    // software display's begin with no timeout).
    std::uint32_t index = 0;
    const VkResult acquired = vkAcquireNextImageKHR(
        p.device, p.swapchain, 0, VK_NULL_HANDLE, VK_NULL_HANDLE, &index
    );
    if (acquired == VK_NOT_READY || acquired == VK_TIMEOUT) {
        return false;
    }
    if (!ok("vkAcquireNextImageKHR", acquired)) {
        return false;
    }
    if (!ok("vkResetFences", vkResetFences(p.device, 1, &p.done))
        || !ok("vkResetCommandBuffer", vkResetCommandBuffer(p.commands, 0))) {
        return false;
    }

    const VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!ok("vkBeginCommandBuffer", vkBeginCommandBuffer(p.commands, &begin))) {
        return false;
    }
    write_picture(p, view, layout);

    const VkClearValue clear = {.color = {.float32 = {0.0f, 0.0f, 0.0f, 1.0f}}};
    const VkRenderPassBeginInfo pass = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = p.pass,
        .framebuffer = p.framebuffers[index],
        .renderArea = {{0, 0}, {kWidth, kHeight}},
        .clearValueCount = 1,
        .pClearValues = &clear,
    };
    vkCmdBeginRenderPass(p.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(p.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, p.pipeline);
    vkCmdBindDescriptorSets(
        p.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, p.pipeline_layout, 0, 1, &p.descriptor, 0,
        nullptr
    );
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(p.commands, 0, 1, &p.quad, &offset);

    // The picture keeps its shape in the display's middle, as the software scale places it.
    const Shown shown = shown_rect(static_cast<int>(kWidth), static_cast<int>(kHeight), aspect);
    const VkViewport viewport = {
        static_cast<float>(shown.left),
        static_cast<float>(shown.top),
        static_cast<float>(shown.width),
        static_cast<float>(shown.height),
        0.0f,
        1.0f,
    };
    const VkRect2D scissor = {
        {shown.left, shown.top},
        {static_cast<std::uint32_t>(shown.width), static_cast<std::uint32_t>(shown.height)}
    };
    vkCmdSetViewport(p.commands, 0, 1, &viewport);
    vkCmdSetScissor(p.commands, 0, 1, &scissor);
    vkCmdDraw(p.commands, kQuadVertices, 1, 0, 0);
    vkCmdEndRenderPass(p.commands);

    if (!ok("vkEndCommandBuffer", vkEndCommandBuffer(p.commands))) {
        return false;
    }

    // The frame is waited for before it is shown: one frame in flight, so the picture's buffer
    // can be written again on the next tick.
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &p.commands,
    };
    if (!ok("vkQueueSubmit", vkQueueSubmit(p.queue, 1, &submit, p.done))
        || !ok("vkWaitForFences", vkWaitForFences(p.device, 1, &p.done, VK_TRUE, UINT64_MAX))) {
        return false;
    }

    const VkPresentInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .swapchainCount = 1,
        .pSwapchains = &p.swapchain,
        .pImageIndices = &index,
    };
    return ok("vkQueuePresentKHR", vkQueuePresentKHR(p.queue, &info));
}

// Closes what the GPU present made, in the order its owners free it.
void close(Present& p) {
    if (p.device != VK_NULL_HANDLE) {
        (void)vkDeviceWaitIdle(p.device);
        if (p.staging_mapped != nullptr) {
            vkUnmapMemory(p.device, p.staging_memory);
            p.staging_mapped = nullptr;
        }
        vkDestroyBuffer(p.device, p.staging, nullptr);
        vkFreeMemory(p.device, p.staging_memory, nullptr);
        vkDestroyImageView(p.device, p.texture_view, nullptr);
        vkDestroyImage(p.device, p.texture, nullptr);
        vkFreeMemory(p.device, p.texture_memory, nullptr);
        vkDestroyDescriptorPool(p.device, p.descriptor_pool, nullptr);
        vkDestroySampler(p.device, p.sampler, nullptr);
        vkDestroyPipeline(p.device, p.pipeline, nullptr);
        vkDestroyPipelineLayout(p.device, p.pipeline_layout, nullptr);
        vkDestroyDescriptorSetLayout(p.device, p.set_layout, nullptr);
        vkDestroyBuffer(p.device, p.quad, nullptr);
        vkFreeMemory(p.device, p.quad_memory, nullptr);
        for (std::uint32_t i = 0; i < p.image_count; ++i) {
            vkDestroyFramebuffer(p.device, p.framebuffers[i], nullptr);
            vkDestroyImageView(p.device, p.views[i], nullptr);
        }
        vkDestroyRenderPass(p.device, p.pass, nullptr);
        vkDestroyFence(p.device, p.done, nullptr);
        vkDestroyCommandPool(p.device, p.pool, nullptr);
        // The swapchain closes xsdk_present, which the display was opened by.
        vkDestroySwapchainKHR(p.device, p.swapchain, nullptr);
    }
    if (p.instance != VK_NULL_HANDLE && p.surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(p.instance, p.surface, nullptr);
    }
    // The device and instance are the raster's (vk_gl), not this present's.
    p = Present{};
}

}  // namespace

bool gpu_present_start(
    unsigned long long instance,
    unsigned long long physical,
    unsigned long long device,
    unsigned long long queue,
    unsigned queue_family
) {
    Present& p = present();

    // Once: after a failure the CPU display keeps the picture, and the two never both open
    // xsdk_present.
    static bool tried = false;

    if (p.up) {
        return true;
    }
    if (tried || instance == 0 || device == 0) {
        return false;
    }
    tried = true;

    // The device and queue are the raster's (one GPU owner in the process); the present makes
    // its display and drawing objects on them.
    p.instance = from_handle<VkInstance>(instance);
    p.physical = from_handle<VkPhysicalDevice>(physical);
    p.device = from_handle<VkDevice>(device);
    p.queue = from_handle<VkQueue>(queue);
    (void)queue_family;

    // The shaders' Xenos microcode is compiled once and kept under the game's folder.
    v4x_set_shader_cache(".");

    const VkCommandPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
    };
    VkCommandBufferAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    const VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (ok("vkCreateCommandPool", vkCreateCommandPool(p.device, &pool_info, nullptr, &p.pool))) {
        allocate.commandPool = p.pool;
        if (!ok(
                "vkAllocateCommandBuffers",
                vkAllocateCommandBuffers(p.device, &allocate, &p.commands)
            )) {
            p.commands = VK_NULL_HANDLE;
        }
    }
    if (p.commands == VK_NULL_HANDLE
        || !ok("vkCreateFence", vkCreateFence(p.device, &fence, nullptr, &p.done))
        || !make_surface(p) || !make_swapchain(p) || !make_pass(p) || !make_pipeline(p)) {
        close(p);
        return false;
    }

    p.up = true;
    log::info(
        "gpu present: {}x{} through vulkan4xenon, {} swapchain images", kWidth, kHeight, p.image_count
    );
    return true;
}

bool gpu_present_picture(
    const std::uint32_t* pixels, int width, int height, float aspect
) {
    Present& p = present();

    if (!p.up || pixels == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    return upload_picture(p, pixels, width, height)
        && draw(p, p.texture_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, aspect);
}

bool gpu_present_image(
    unsigned long long image, unsigned long long view, int layout, int width, int height, float aspect
) {
    Present& p = present();
    (void)image;
    (void)width;
    (void)height;

    if (!p.up || view == 0) {
        return false;
    }
    return draw(p, from_handle<VkImageView>(view), static_cast<VkImageLayout>(layout), aspect);
}

void gpu_present_shutdown() {
    Present& p = present();

    if (p.instance != VK_NULL_HANDLE) {
        close(p);
    }
}

}  // namespace openrac::replay
