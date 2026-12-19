// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// The GPU present of the 360 replay (ADR-013): the display's swapchain through Vulkan
// (vulkan4xenon), so the picture is drawn by the Xenos instead of the CPU. This first step clears
// each frame to a colour that changes, proving the swapchain path inside the title; the replay's
// picture as a texture comes next.

#include "vk_present.h"

#include <vulkan/vulkan.h>

#include "common/log.h"
#include "vulkan4xenon.h"

namespace openrac::replay {
namespace {

// The display's size, the one xsdk_present gives the port's display (720p).
constexpr std::uint32_t kWidth = 1280;
constexpr std::uint32_t kHeight = 720;
constexpr std::uint32_t kMaxImages = 4;

const char* const kInstanceExtensions[] = {VK_KHR_SURFACE_EXTENSION_NAME,
                                            VK_KHR_DISPLAY_EXTENSION_NAME};
const char* const kDeviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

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
    VkSemaphore acquired = VK_NULL_HANDLE;  // the image is acquired
    VkSemaphore drawn = VK_NULL_HANDLE;     // the frame is ready to show
    VkFence done = VK_NULL_HANDLE;          // the frame is drawn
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
    return ok("vkCreateDisplayPlaneSurfaceKHR", vkCreateDisplayPlaneSurfaceKHR(p.instance, &info, nullptr, &p.surface));
}

// The swapchain of the display's images and their views.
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

// The pass every frame runs: its colour attachment cleared, nothing drawn yet, then shown.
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

}  // namespace

bool gpu_present_start() {
    Present& p = present();

    if (p.up) {
        return true;
    }

    const VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "openrac",
        .apiVersion = VK_API_VERSION_1_0,
    };
    const VkInstanceCreateInfo instance_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
        .enabledExtensionCount = 2,
        .ppEnabledExtensionNames = kInstanceExtensions,
    };
    if (!ok("vkCreateInstance", vkCreateInstance(&instance_info, nullptr, &p.instance))) {
        return false;
    }
    std::uint32_t count = 1;
    if (!ok(
            "vkEnumeratePhysicalDevices", vkEnumeratePhysicalDevices(p.instance, &count, &p.physical)
        )) {
        return false;
    }
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = 0,
        .queueCount = 1,
        .pQueuePriorities = &priority,
    };
    const VkDeviceCreateInfo device_info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &queue,
        .enabledExtensionCount = 1,
        .ppEnabledExtensionNames = kDeviceExtensions,
    };
    if (!ok("vkCreateDevice", vkCreateDevice(p.physical, &device_info, nullptr, &p.device))) {
        return false;
    }
    vkGetDeviceQueue(p.device, 0, 0, &p.queue);

    if (!make_surface(p) || !make_swapchain(p) || !make_pass(p)) {
        return false;
    }

    const VkCommandPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
    };
    if (!ok("vkCreateCommandPool", vkCreateCommandPool(p.device, &pool_info, nullptr, &p.pool))) {
        return false;
    }
    const VkCommandBufferAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = p.pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    if (!ok("vkAllocateCommandBuffers", vkAllocateCommandBuffers(p.device, &allocate, &p.commands))) {
        return false;
    }
    const VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    const VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (!ok("vkCreateSemaphore", vkCreateSemaphore(p.device, &semaphore, nullptr, &p.acquired))
        || !ok("vkCreateSemaphore", vkCreateSemaphore(p.device, &semaphore, nullptr, &p.drawn))
        || !ok("vkCreateFence", vkCreateFence(p.device, &fence, nullptr, &p.done))) {
        return false;
    }

    p.up = true;
    return true;
}

bool gpu_present_show(std::uint32_t colour) {
    Present& p = present();

    if (!p.up) {
        return false;
    }

    std::uint32_t index = 0;
    if (!ok(
            "vkAcquireNextImageKHR",
            vkAcquireNextImageKHR(
                p.device, p.swapchain, UINT64_MAX, p.acquired, VK_NULL_HANDLE, &index
            )
        )) {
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
    const VkClearValue clear = {
        .color = {.float32 = {
            ((colour >> 16) & 0xFF) / 255.0f,
            ((colour >> 8) & 0xFF) / 255.0f,
            (colour & 0xFF) / 255.0f,
            ((colour >> 24) & 0xFF) / 255.0f,
        }}
    };
    const VkRenderPassBeginInfo pass = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = p.pass,
        .framebuffer = p.framebuffers[index],
        .renderArea = {{0, 0}, {kWidth, kHeight}},
        .clearValueCount = 1,
        .pClearValues = &clear,
    };
    vkCmdBeginRenderPass(p.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(p.commands);
    if (!ok("vkEndCommandBuffer", vkEndCommandBuffer(p.commands))) {
        return false;
    }

    const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &p.acquired,
        .pWaitDstStageMask = &wait,
        .commandBufferCount = 1,
        .pCommandBuffers = &p.commands,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &p.drawn,
    };
    if (!ok("vkQueueSubmit", vkQueueSubmit(p.queue, 1, &submit, p.done))
        || !ok("vkWaitForFences", vkWaitForFences(p.device, 1, &p.done, VK_TRUE, UINT64_MAX))) {
        return false;
    }

    const VkPresentInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &p.drawn,
        .swapchainCount = 1,
        .pSwapchains = &p.swapchain,
        .pImageIndices = &index,
    };
    return ok("vkQueuePresentKHR", vkQueuePresentKHR(p.queue, &info));
}

void gpu_present_shutdown() {
    Present& p = present();

    if (p.device != VK_NULL_HANDLE) {
        (void)vkDeviceWaitIdle(p.device);
    }
    p.up = false;
}

}  // namespace openrac::replay
