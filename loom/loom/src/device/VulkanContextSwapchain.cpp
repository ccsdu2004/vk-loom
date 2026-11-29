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

Expected<void, Error> VulkanContext::createCommandResources() {
    command_pools_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);
    command_buffers_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = graphics_family_;

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_info.commandBufferCount = 1;

    for (uint32_t slot = 0; slot < kMaxFramesInFlight; ++slot) {
        VkResult result =
            vkCreateCommandPool(device_, &pool_info, nullptr,
                                &command_pools_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkCreateCommandPool", result);
        }
        allocate_info.commandPool = command_pools_[slot];
        result = vkAllocateCommandBuffers(device_, &allocate_info,
                                          &command_buffers_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkAllocateCommandBuffers", result);
        }
    }

    VkCommandPoolCreateInfo upload_pool_info{};
    upload_pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    upload_pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT |
                             VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    upload_pool_info.queueFamilyIndex = graphics_family_;
    VkResult result =
        vkCreateCommandPool(device_, &upload_pool_info, nullptr, &upload_pool_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateCommandPool", result);
    }

    VkFenceCreateInfo upload_fence_info{};
    upload_fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    result = vkCreateFence(device_, &upload_fence_info, nullptr,
                           &upload_fence_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateFence", result);
    }
    return {};
}

Expected<void, Error> VulkanContext::createSyncResources() {
    image_available_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);
    in_flight_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);

    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (uint32_t slot = 0; slot < kMaxFramesInFlight; ++slot) {
        VkResult result = vkCreateSemaphore(device_, &semaphore_info, nullptr,
                                            &image_available_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkCreateSemaphore", result);
        }
        result = vkCreateFence(device_, &fence_info, nullptr,
                               &in_flight_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkCreateFence", result);
        }
    }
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

void VulkanContext::recoverAcquiredImage(uint32_t slot) noexcept {
    recreate_pending_ = true;
    if (device_ == VK_NULL_HANDLE) {
        return;
    }
    if (slot < image_available_.size()) {
        // The acquire may have left the binary semaphore signaled; replace it
        // so a later acquire starts from a clean state. The acquired image is
        // released when the old swapchain is destroyed during recreation.
        if (image_available_[slot] != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, image_available_[slot], nullptr);
            image_available_[slot] = VK_NULL_HANDLE;
        }
        VkSemaphoreCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(device_, &info, nullptr,
                              &image_available_[slot]) != VK_SUCCESS) {
            image_available_[slot] = VK_NULL_HANDLE;
        }
    }
}

void VulkanContext::recoverFrameSlot(uint32_t slot, VkFence fence) noexcept {
    if (device_ == VK_NULL_HANDLE) {
        return;
    }
    VkFence target = fence;
    if (target == VK_NULL_HANDLE && slot < in_flight_.size()) {
        target = in_flight_[slot];
    }
    if (target == VK_NULL_HANDLE) {
        return;
    }
    // The fence was reset in beginFrame but the submission never happened.
    // An empty queue submission re-signals it once preceding work completes.
    (void)vkResetFences(device_, 1, &target);
    (void)vkQueueSubmit(graphics_queue_, 0, nullptr, target);
}

void VulkanContext::abandonSwapchainAfterFailure() noexcept {
    recreate_pending_ = true;
    if (device_ == VK_NULL_HANDLE) {
        swapchain_ = VK_NULL_HANDLE;
        return;
    }
    // A new swapchain was created, which retires the old one. Discard the old
    // resources so the next recreate starts from a clean state.
    (void)vkDeviceWaitIdle(device_);
    for (VkImageView view : image_views_) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    image_views_.clear();
    images_.clear();
    for (VkSemaphore semaphore : render_finished_) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }
    }
    render_finished_.clear();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
    image_layouts_.clear();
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

Expected<uint32_t, Error> VulkanContext::beginFrame(
    uint32_t slot, VkFence wait_fence, VkCommandPool command_pool,
    VkCommandBuffer command_buffer) {
    if (slot >= kMaxFramesInFlight ||
        (!headless_ && swapchain_ == VK_NULL_HANDLE)) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::beginFrame: invalid frame slot or "
                     "swapchain"};
    }
    current_frame_slot_ = slot;

    VkFence frame_fence =
        wait_fence != VK_NULL_HANDLE ? wait_fence : in_flight_[slot];
    VkResult result = vkWaitForFences(device_, 1, &frame_fence, VK_TRUE,
                                      std::numeric_limits<uint64_t>::max());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkWaitForFences", result);
    }

    if (timestamp_pool_ != VK_NULL_HANDLE && timestamp_written_[slot]) {
        uint64_t timestamps[2]{};
        const VkResult query_result = vkGetQueryPoolResults(
            device_, timestamp_pool_, slot * 2, 2, sizeof(timestamps),
            timestamps, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        if (query_result == VK_SUCCESS && timestamps[1] >= timestamps[0]) {
            const double delta = static_cast<double>(timestamps[1] -
                                                     timestamps[0]);
            last_gpu_frame_time_seconds_ = static_cast<float>(
                delta * static_cast<double>(timestamp_period_) * 1.0e-9);
        }
        timestamp_written_[slot] = false;
    }

    uint32_t image_index = 0;
    bool acquired = false;
    if (!headless_) {
        if (VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_ACQUIRE")) {
            recreate_pending_ = true;
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanContext::beginFrame: injected acquire failure"};
        }
        result = vkAcquireNextImageKHR(
            device_, swapchain_, std::numeric_limits<uint64_t>::max(),
            image_available_[slot], VK_NULL_HANDLE, &image_index);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            recreate_pending_ = true;
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanContext::beginFrame: swapchain is out of date"};
        }
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            return VulkanContextHelpers::vulkanError("vkAcquireNextImageKHR", result);
        }
        if (result == VK_SUBOPTIMAL_KHR) {
            recreate_pending_ = true;
        }
        acquired = true;
    }

    if (acquired && VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_AFTER_ACQUIRE")) {
        recoverAcquiredImage(slot);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::beginFrame: injected post-acquire failure"};
    }

    VkCommandPool pool = command_pool != VK_NULL_HANDLE
                             ? command_pool
                             : command_pools_[slot];
    VkCommandBuffer buffer = command_buffer != VK_NULL_HANDLE
                                 ? command_buffer
                                 : command_buffers_[slot];
    result = vkResetCommandPool(device_, pool, 0);
    if (result != VK_SUCCESS) {
        if (acquired) {
            recoverAcquiredImage(slot);
        }
        return VulkanContextHelpers::vulkanError("vkResetCommandPool", result);
    }

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(buffer, &begin_info);
    if (result != VK_SUCCESS) {
        if (acquired) {
            recoverAcquiredImage(slot);
        }
        return VulkanContextHelpers::vulkanError("vkBeginCommandBuffer", result);
    }

    if (timestamp_pool_ != VK_NULL_HANDLE) {
        vkCmdResetQueryPool(buffer, timestamp_pool_, slot * 2, 2);
        vkCmdWriteTimestamp(buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            timestamp_pool_, slot * 2);
    }

    result = vkResetFences(device_, 1, &frame_fence);
    if (result != VK_SUCCESS) {
        (void)vkEndCommandBuffer(buffer);
        if (acquired) {
            recoverAcquiredImage(slot);
        }
        return VulkanContextHelpers::vulkanError("vkResetFences", result);
    }

    return image_index;
}

Expected<void, Error> VulkanContext::endFrame(
    uint32_t slot, uint32_t image_index, VkSemaphore signal_timeline,
    uint64_t signal_value, VkFence signal_fence,
    VkCommandBuffer command_buffer,
    std::span<const VkSemaphore> extra_waits, bool* submitted,
    bool present) {
    if (submitted != nullptr) {
        *submitted = false;
    }
    if (slot >= kMaxFramesInFlight ||
        (!headless_ && image_index >= images_.size())) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::endFrame: invalid frame or image index"};
    }

    VkFence frame_fence =
        signal_fence != VK_NULL_HANDLE ? signal_fence : in_flight_[slot];
    VkCommandBuffer active_command_buffer =
        command_buffer != VK_NULL_HANDLE ? command_buffer
                                          : command_buffers_[slot];

    if (timestamp_pool_ != VK_NULL_HANDLE) {
        vkCmdWriteTimestamp(active_command_buffer,
                            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            timestamp_pool_, slot * 2 + 1);
    }

    VkResult result = vkEndCommandBuffer(active_command_buffer);
    if (result != VK_SUCCESS) {
        recoverFrameSlot(slot, frame_fence);
        return VulkanContextHelpers::vulkanError("vkEndCommandBuffer", result);
    }

    if (headless_) {
        submit_wait_stages_.assign(extra_waits.size(),
                                   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
        submit_wait_values_.assign(extra_waits.size(), 0);
        VkSubmitInfo submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        if (!extra_waits.empty()) {
            submit_info.waitSemaphoreCount =
                static_cast<uint32_t>(extra_waits.size());
            submit_info.pWaitSemaphores = extra_waits.data();
            submit_info.pWaitDstStageMask = submit_wait_stages_.data();
        }
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &active_command_buffer;
        if (signal_timeline != VK_NULL_HANDLE) {
            submit_info.signalSemaphoreCount = 1;
            submit_info.pSignalSemaphores = &signal_timeline;
        }

        // Must outlive vkQueueSubmit(): the submit info only stores a pointer.
        const uint64_t headless_signal_values[1] = {signal_value};
        VkTimelineSemaphoreSubmitInfo timeline_info{};
        if (signal_timeline != VK_NULL_HANDLE && signal_value != 0) {
            timeline_info.sType =
                VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
            timeline_info.waitSemaphoreValueCount =
                static_cast<uint32_t>(submit_wait_values_.size());
            timeline_info.pWaitSemaphoreValues =
                submit_wait_values_.empty() ? nullptr
                                            : submit_wait_values_.data();
            timeline_info.signalSemaphoreValueCount = 1;
            timeline_info.pSignalSemaphoreValues = headless_signal_values;
            submit_info.pNext = &timeline_info;
        }

        result = vkQueueSubmit(graphics_queue_, 1, &submit_info, frame_fence);
        if (result != VK_SUCCESS) {
            recoverFrameSlot(slot, frame_fence);
            return VulkanContextHelpers::vulkanError("vkQueueSubmit", result);
        }
        if (timestamp_pool_ != VK_NULL_HANDLE) {
            timestamp_written_[slot] = true;
        }
        if (submitted != nullptr) {
            *submitted = true;
        }
        return {};
    }

    auto& wait_semaphores = submit_wait_semaphores_;
    auto& wait_stages = submit_wait_stages_;
    wait_semaphores.clear();
    wait_stages.clear();
    wait_semaphores.reserve(1 + extra_waits.size());
    wait_stages.reserve(1 + extra_waits.size());
    wait_semaphores.push_back(image_available_[slot]);
    wait_stages.push_back(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    for (VkSemaphore semaphore : extra_waits) {
        wait_semaphores.push_back(semaphore);
        wait_stages.push_back(VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }
    submit_wait_values_.assign(wait_semaphores.size(), 0);

    const bool will_present =
        present && !VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_PRESENT");
    VkSemaphore signal_semaphores[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    uint64_t signal_values[2] = {0, 0};
    uint32_t signal_count = 0;
    if (will_present) {
        signal_semaphores[signal_count] = render_finished_[image_index];
        ++signal_count;
    }
    if (signal_timeline != VK_NULL_HANDLE) {
        signal_semaphores[signal_count] = signal_timeline;
        signal_values[signal_count] = signal_value;
        ++signal_count;
    }

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.waitSemaphoreCount =
        static_cast<uint32_t>(wait_semaphores.size());
    submit_info.pWaitSemaphores = wait_semaphores.data();
    submit_info.pWaitDstStageMask = wait_stages.data();
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &active_command_buffer;
    submit_info.signalSemaphoreCount = signal_count;
    submit_info.pSignalSemaphores = signal_semaphores;

    VkTimelineSemaphoreSubmitInfo timeline_info{};
    if (signal_timeline != VK_NULL_HANDLE && signal_value != 0) {
        timeline_info.sType =
            VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
        timeline_info.waitSemaphoreValueCount =
            static_cast<uint32_t>(submit_wait_values_.size());
        timeline_info.pWaitSemaphoreValues = submit_wait_values_.data();
        timeline_info.signalSemaphoreValueCount = signal_count;
        timeline_info.pSignalSemaphoreValues = signal_values;
        submit_info.pNext = &timeline_info;
    }

    if (VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_SUBMIT")) {
        recoverAcquiredImage(slot);
        recoverFrameSlot(slot, frame_fence);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::endFrame: injected submit failure"};
    }
    result = vkQueueSubmit(graphics_queue_, 1, &submit_info, frame_fence);
    if (result != VK_SUCCESS) {
        recoverFrameSlot(slot, frame_fence);
        return VulkanContextHelpers::vulkanError("vkQueueSubmit", result);
    }
    if (timestamp_pool_ != VK_NULL_HANDLE) {
        timestamp_written_[slot] = true;
    }
    if (submitted != nullptr) {
        *submitted = true;
    }
    if (!will_present) {
        // The image was acquired but not presented; rebuild the swapchain so
        // the acquired image is released on the next frame. The render_finished
        // semaphore is intentionally not signaled because no present consumes
        // it.
        recreate_pending_ = true;
        return {};
    }

    ++present_count_;
    VkPresentInfoKHR present_info{};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &render_finished_[image_index];
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &swapchain_;
    present_info.pImageIndices = &image_index;

    result = vkQueuePresentKHR(present_queue_, &present_info);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        recreate_pending_ = true;
        return {};
    }
    if (result != VK_SUCCESS) {
        // Submission succeeded; the frame's fence will be signaled once the
        // GPU work completes. Only the swapchain needs to be rebuilt.
        recreate_pending_ = true;
        return VulkanContextHelpers::vulkanError("vkQueuePresentKHR", result);
    }
    return {};
}

}  // namespace loom::detail
