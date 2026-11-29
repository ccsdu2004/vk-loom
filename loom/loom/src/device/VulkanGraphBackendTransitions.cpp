#include "VulkanGraphBackend.h"

#include "VulkanBarriers.h"
#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"
#include "VulkanConversions.h"
#include "VulkanGraphHelpers.h"
#include "VulkanRenderPass.h"

#include <loom/internal/Buffer.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>
#include <unordered_map>
#include <vector>

namespace loom::detail {

void VulkanGraphBackend::transition(CommandBuffer& command_buffer,
                                    const void* token, bool is_buffer,
                                    GraphResourceUsage from,
                                    GraphResourceUsage to) {
    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }

    // planBarriers() seeds its state from lastUsage(), so the backend's
    // tracked state is authoritative and stays in sync with the plan.
    const VkPipelineStageFlags destination_stage = GraphVulkanHelpers::stagesFor(to);

    if (is_buffer) {
        auto found = buffers_.find(token);
        if (found == buffers_.end()) {
            return;
        }
        BufferData& data = found->second;
        const GraphResourceUsage effective_from = data.last_usage;
        const VkBufferMemoryBarrier barrier = bufferMemoryBarrier(
            data.allocation.buffer, GraphVulkanHelpers::accessFor(effective_from, false),
            GraphVulkanHelpers::accessFor(to, false));
        vkCmdPipelineBarrier(native, GraphVulkanHelpers::stagesFor(effective_from),
                             destination_stage, 0, 0, nullptr, 1, &barrier, 0,
                             nullptr);
        data.last_usage = to;
        return;
    }

    auto found = textures_.find(token);
    if (found == textures_.end()) {
        return;
    }
    TextureData& data = found->second;
    const GraphResourceUsage effective_from = data.last_usage;

    const VkImageMemoryBarrier barrier = imageMemoryBarrier(
        data.allocation.image, data.layout, GraphVulkanHelpers::layoutFor(to, data.aspect),
        GraphVulkanHelpers::accessFor(effective_from, data.depth), GraphVulkanHelpers::accessFor(to, data.depth),
        data.aspect, 0, VK_REMAINING_MIP_LEVELS, 0,
        VK_REMAINING_ARRAY_LAYERS);

    vkCmdPipelineBarrier(native, GraphVulkanHelpers::stagesFor(effective_from), destination_stage,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    data.layout = barrier.newLayout;
    data.last_usage = to;
    if (token != nullptr) {
        static_cast<Texture*>(const_cast<void*>(token))
            ->setImageLayout(static_cast<uint32_t>(barrier.newLayout));
    }
}

GraphResourceUsage VulkanGraphBackend::lastUsage(const void* token,
                                                 bool is_buffer) const {
    if (is_buffer) {
        const auto found = buffers_.find(token);
        return found == buffers_.end() ? GraphResourceUsage::Undefined
                                       : found->second.last_usage;
    }
    const auto found = textures_.find(token);
    return found == textures_.end() ? GraphResourceUsage::Undefined
                                    : found->second.last_usage;
}

void VulkanGraphBackend::transitionSwapchain(
    CommandBuffer& command_buffer, VkImageLayout new_layout,
    VkAccessFlags src_access, VkPipelineStageFlags src_stage,
    VkPipelineStageFlags dst_stage, VkAccessFlags dst_access) {
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= swapchain_layouts_.size()) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }

    const VkImageMemoryBarrier barrier = imageMemoryBarrier(
        context_.images()[current_image_],
        swapchain_layouts_[current_image_], new_layout, src_access,
        dst_access, VK_IMAGE_ASPECT_COLOR_BIT);

    vkCmdPipelineBarrier(native, src_stage, dst_stage, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
    swapchain_layouts_[current_image_] = new_layout;
}

}  // namespace loom::detail
