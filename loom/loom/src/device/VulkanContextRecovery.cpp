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

}  // namespace loom::detail
