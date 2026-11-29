#define GLFW_INCLUDE_NONE
#include "VulkanContext.h"

#include "VulkanBarriers.h"
#include "VulkanContextHelpers.h"
#include "VulkanValidation.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <utility>

namespace loom::detail {

Expected<void, Error> VulkanContext::createSwapchain(uint32_t width,
                                                     uint32_t height) {
    if (device_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: device is not ready"};
    }

    VkSurfaceCapabilitiesKHR capabilities{};
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
        physical_device_, surface_, &capabilities);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
                           result);
    }

    VkExtent2D extent{};
    if (capabilities.currentExtent.width !=
        std::numeric_limits<uint32_t>::max()) {
        extent = capabilities.currentExtent;
    } else {
        extent.width =
            clampExtent(width, capabilities.minImageExtent.width,
                        capabilities.maxImageExtent.width);
        extent.height =
            clampExtent(height, capabilities.minImageExtent.height,
                        capabilities.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: swapchain extent is zero"};
    }

    uint32_t format_count = 0;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_,
                                                  &format_count, nullptr);
    if (result != VK_SUCCESS || format_count == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: surface has no formats"};
    }
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(
        physical_device_, surface_, &format_count, formats.data());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkGetPhysicalDeviceSurfaceFormatsKHR", result);
    }

    VkSurfaceFormatKHR surface_format = formats.front();
    for (const VkSurfaceFormatKHR& candidate : formats) {
        if (candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
            (candidate.format == VK_FORMAT_B8G8R8A8_SRGB ||
             candidate.format == VK_FORMAT_R8G8B8A8_SRGB)) {
            surface_format = candidate;
            break;
        }
    }

    uint32_t mode_count = 0;
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        physical_device_, surface_, &mode_count, nullptr);
    if (result != VK_SUCCESS || mode_count == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: surface has no present modes"};
    }
    std::vector<VkPresentModeKHR> modes(mode_count);
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        physical_device_, surface_, &mode_count, modes.data());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkGetPhysicalDeviceSurfacePresentModesKHR",
                           result);
    }

    const PresentMode available_modes[] = {
        PresentMode::Fifo, PresentMode::FifoRelaxed, PresentMode::Mailbox,
        PresentMode::Immediate};
    std::vector<PresentMode> supported_modes;
    supported_modes.reserve(std::size(available_modes));
    for (PresentMode mode : available_modes) {
        if (std::find(modes.begin(), modes.end(), VulkanContextHelpers::toVulkan(mode)) !=
            modes.end()) {
            supported_modes.push_back(mode);
        }
    }

    const PresentMode resolved =
        present_policy_ != nullptr
            ? present_policy_->resolveMode(supported_modes)
            : present_mode_;
    resolved_present_mode_ = resolved;

    const VkPresentModeKHR desired = VulkanContextHelpers::toVulkan(resolved);
    VkPresentModeKHR selected_mode = VK_PRESENT_MODE_FIFO_KHR;
    for (VkPresentModeKHR mode : modes) {
        if (mode == desired) {
            selected_mode = mode;
            break;
        }
    }
    if (selected_mode != desired) {
        resolved_present_mode_ = PresentMode::Fifo;
        std::fprintf(stderr,
                     "loom: present mode %s is unsupported; falling back to "
                     "Fifo\n",
                     VulkanContextHelpers::modeName(resolved));
    }

    uint32_t image_count = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 &&
        image_count > capabilities.maxImageCount) {
        image_count = capabilities.maxImageCount;
    }

    VkCompositeAlphaFlagBitsKHR composite_alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if ((capabilities.supportedCompositeAlpha &
         VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) == 0) {
        const VkCompositeAlphaFlagBitsKHR candidates[] = {
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        };
        for (VkCompositeAlphaFlagBitsKHR candidate : candidates) {
            if ((capabilities.supportedCompositeAlpha & candidate) != 0) {
                composite_alpha = candidate;
                break;
            }
        }
    }

    const uint32_t family_indices[] = {graphics_family_, present_family_};
    const bool shared = graphics_family_ != present_family_;

    VkSwapchainCreateInfoKHR create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    create_info.surface = surface_;
    create_info.minImageCount = image_count;
    create_info.imageFormat = surface_format.format;
    create_info.imageColorSpace = surface_format.colorSpace;
    create_info.imageExtent = extent;
    create_info.imageArrayLayers = 1;
    create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                             VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    create_info.imageSharingMode =
        shared ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
    create_info.queueFamilyIndexCount = shared ? 2u : 0u;
    create_info.pQueueFamilyIndices = shared ? family_indices : nullptr;
    create_info.preTransform = capabilities.currentTransform;
    create_info.compositeAlpha = composite_alpha;
    create_info.presentMode = selected_mode;
    create_info.clipped = VK_TRUE;
    create_info.oldSwapchain = swapchain_;

    VkSwapchainKHR new_swapchain = VK_NULL_HANDLE;
    if (VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_SWAPCHAIN")) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createSwapchain: injected failure"};
    }
    result = vkCreateSwapchainKHR(device_, &create_info, nullptr,
                                  &new_swapchain);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateSwapchainKHR", result);
    }

    uint32_t actual_image_count = 0;
    result = vkGetSwapchainImagesKHR(device_, new_swapchain,
                                     &actual_image_count, nullptr);
    if (result != VK_SUCCESS || actual_image_count == 0) {
        vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
        abandonSwapchainAfterFailure();
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: swapchain reported no images"};
    }
    std::vector<VkImage> new_images(actual_image_count);
    result = vkGetSwapchainImagesKHR(device_, new_swapchain,
                                     &actual_image_count, new_images.data());
    if (result != VK_SUCCESS) {
        vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
        abandonSwapchainAfterFailure();
        return VulkanContextHelpers::vulkanError("vkGetSwapchainImagesKHR", result);
    }

    std::vector<VkImageView> new_views(actual_image_count, VK_NULL_HANDLE);
    for (uint32_t index = 0; index < actual_image_count; ++index) {
        VkImageViewCreateInfo view_info{};
        view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_info.image = new_images[index];
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = surface_format.format;
        view_info.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_info.subresourceRange.baseMipLevel = 0;
        view_info.subresourceRange.levelCount = 1;
        view_info.subresourceRange.baseArrayLayer = 0;
        view_info.subresourceRange.layerCount = 1;

        result = vkCreateImageView(device_, &view_info, nullptr,
                                   &new_views[index]);
        if (result != VK_SUCCESS) {
            for (VkImageView view : new_views) {
                if (view != VK_NULL_HANDLE) {
                    vkDestroyImageView(device_, view, nullptr);
                }
            }
            vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
            abandonSwapchainAfterFailure();
            return VulkanContextHelpers::vulkanError("vkCreateImageView", result);
        }
    }

    std::vector<VkSemaphore> new_render_finished(actual_image_count,
                                                 VK_NULL_HANDLE);
    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (uint32_t index = 0; index < actual_image_count; ++index) {
        result = vkCreateSemaphore(device_, &semaphore_info, nullptr,
                                   &new_render_finished[index]);
        if (result != VK_SUCCESS) {
            for (VkSemaphore semaphore : new_render_finished) {
                if (semaphore != VK_NULL_HANDLE) {
                    vkDestroySemaphore(device_, semaphore, nullptr);
                }
            }
            for (VkImageView view : new_views) {
                vkDestroyImageView(device_, view, nullptr);
            }
            vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
            abandonSwapchainAfterFailure();
            return VulkanContextHelpers::vulkanError("vkCreateSemaphore", result);
        }
    }

    for (VkImageView view : image_views_) {
        vkDestroyImageView(device_, view, nullptr);
    }
    for (VkSemaphore semaphore : render_finished_) {
        vkDestroySemaphore(device_, semaphore, nullptr);
    }
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    }

    swapchain_ = new_swapchain;
    swapchain_format_ = surface_format.format;
    swapchain_color_space_ = surface_format.colorSpace;
    extent_ = extent;
    width_ = width;
    height_ = height;
    images_ = std::move(new_images);
    image_views_ = std::move(new_views);
    render_finished_ = std::move(new_render_finished);
    image_layouts_.assign(images_.size(), VK_IMAGE_LAYOUT_UNDEFINED);
    recreate_pending_ = false;
    return {};
}

void VulkanContext::destroySwapchainResources() noexcept {
    for (VkImageView view : image_views_) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    image_views_.clear();
    images_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

Expected<void, Error> VulkanContext::recreate(uint32_t width,
                                              uint32_t height,
                                              bool* recreated) {
    if (recreated != nullptr) {
        *recreated = false;
    }
    if (device_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::recreate: device is not ready"};
    }
    if (width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::recreate: window is minimized"};
    }
    if (headless_) {
        if (width == width_ && height == height_ && !recreate_pending_) {
            return {};
        }
        width_ = width;
        height_ = height;
        extent_ = VkExtent2D{width, height};
        recreate_pending_ = false;
        if (recreated != nullptr) {
            *recreated = true;
        }
        return {};
    }
    if (width == width_ && height == height_ && !recreate_pending_ &&
        swapchain_ != VK_NULL_HANDLE) {
        return {};
    }

    const VkResult idle = vkDeviceWaitIdle(device_);
    if (idle != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkDeviceWaitIdle", idle);
    }
    auto result = createSwapchain(width, height);
    if (result && recreated != nullptr) {
        *recreated = true;
    }
    return result;
}

}  // namespace loom::detail
