#include "VulkanCommandBuffer.h"

#include <loom/BufferView.h>
#include <loom/QueryPool.h>
#include <loom/RecordedCommands.h>
#include <loom/internal/Buffer.h>

#include <algorithm>
#include <vector>

namespace loom::detail {

void VulkanCommandBuffer::dispatch(uint32_t group_count_x,
                                   uint32_t group_count_y,
                                   uint32_t group_count_z) {
    if (command_buffer_ == VK_NULL_HANDLE || !compute_pipeline_bound_) {
        return;
    }
    vkCmdDispatch(command_buffer_, group_count_x, group_count_y,
                  group_count_z);
}

void VulkanCommandBuffer::draw(uint32_t vertex_count, uint32_t instance_count,
                               uint32_t first_vertex,
                               uint32_t first_instance) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_) {
        return;
    }
    vkCmdDraw(command_buffer_, vertex_count, instance_count, first_vertex,
              first_instance);
}

void VulkanCommandBuffer::drawIndexed(uint32_t index_count,
                                      uint32_t instance_count,
                                      uint32_t first_index,
                                      int32_t vertex_offset,
                                      uint32_t first_instance) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_) {
        return;
    }
    vkCmdDrawIndexed(command_buffer_, index_count, instance_count,
                     first_index, vertex_offset, first_instance);
}

void VulkanCommandBuffer::drawIndexedIndirect(BufferHandle buffer,
                                              uint64_t offset,
                                              uint32_t draw_count,
                                              uint32_t stride) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_ || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    vkCmdDrawIndexedIndirect(command_buffer_, vk_buffer,
                             static_cast<VkDeviceSize>(offset), draw_count,
                             stride);
}

void VulkanCommandBuffer::drawIndirect(BufferHandle buffer, uint64_t offset,
                                       uint32_t draw_count, uint32_t stride) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_ || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    vkCmdDrawIndirect(command_buffer_, vk_buffer,
                      static_cast<VkDeviceSize>(offset), draw_count, stride);
}

void VulkanCommandBuffer::resetQueryPool(QueryPoolHandle pool,
                                          uint32_t first, uint32_t count) {
    if (command_buffer_ == VK_NULL_HANDLE || !pool ||
        pool.get()->nativeHandle() == nullptr) {
        return;
    }
    const uint32_t pool_count = pool.get()->count();
    if (pool_count == 0 || first >= pool_count) {
        return;
    }
    const uint32_t reset_count =
        count == 0 ? pool_count - first
                   : std::min(count, pool_count - first);
    vkCmdResetQueryPool(
        command_buffer_,
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle()), first,
        reset_count);
}

void VulkanCommandBuffer::beginQuery(QueryPoolHandle pool, uint32_t index) {
    if (command_buffer_ == VK_NULL_HANDLE || !pool ||
        pool.get()->nativeHandle() == nullptr) {
        return;
    }
    if (index >= pool.get()->count()) {
        return;
    }
    const VkQueryPool query_pool =
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle());
    active_query_pool_ = query_pool;
    active_query_index_ = index;
    vkCmdBeginQuery(command_buffer_, query_pool, index, 0);
}

void VulkanCommandBuffer::endQuery(QueryPoolHandle pool) {
    if (command_buffer_ == VK_NULL_HANDLE || !pool ||
        pool.get()->nativeHandle() == nullptr) {
        return;
    }
    const VkQueryPool query_pool =
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle());
    if (active_query_pool_ != query_pool) {
        return;
    }
    vkCmdEndQuery(command_buffer_, query_pool, active_query_index_);
    active_query_pool_ = VK_NULL_HANDLE;
    active_query_index_ = 0;
}

void VulkanCommandBuffer::executeCommands(RecordedCommandsHandle commands) {
    if (command_buffer_ == VK_NULL_HANDLE || !commands ||
        commands.get()->nativeHandle() == nullptr) {
        return;
    }
    const VkCommandBuffer secondary = reinterpret_cast<VkCommandBuffer>(
        commands.get()->nativeHandle());
    vkCmdExecuteCommands(command_buffer_, 1, &secondary);
}

void VulkanCommandBuffer::setViewport(const Viewport& viewport) {
    if (command_buffer_ == VK_NULL_HANDLE) {
        return;
    }
    VkViewport vk_viewport{};
    vk_viewport.x = viewport.x;
    vk_viewport.y = viewport.y;
    vk_viewport.width = viewport.width;
    vk_viewport.height = viewport.height;
    vk_viewport.minDepth = viewport.min_depth;
    vk_viewport.maxDepth = viewport.max_depth;
    vkCmdSetViewport(command_buffer_, 0, 1, &vk_viewport);
}

void VulkanCommandBuffer::setViewports(
    std::span<const Viewport> viewports) {
    if (command_buffer_ == VK_NULL_HANDLE || viewports.empty()) {
        return;
    }
    std::vector<VkViewport> converted;
    converted.reserve(viewports.size());
    for (const Viewport& viewport : viewports) {
        VkViewport vk_viewport{};
        vk_viewport.x = viewport.x;
        vk_viewport.y = viewport.y;
        vk_viewport.width = viewport.width;
        vk_viewport.height = viewport.height;
        vk_viewport.minDepth = viewport.min_depth;
        vk_viewport.maxDepth = viewport.max_depth;
        converted.push_back(vk_viewport);
    }
    vkCmdSetViewport(command_buffer_, 0,
                     static_cast<uint32_t>(converted.size()),
                     converted.data());
}

void VulkanCommandBuffer::setScissor(const Rect2D& scissor) {
    if (command_buffer_ == VK_NULL_HANDLE) {
        return;
    }
    VkRect2D vk_scissor{};
    vk_scissor.offset.x = scissor.x;
    vk_scissor.offset.y = scissor.y;
    vk_scissor.extent.width = scissor.width;
    vk_scissor.extent.height = scissor.height;
    vkCmdSetScissor(command_buffer_, 0, 1, &vk_scissor);
}

void VulkanCommandBuffer::setStencilReference(uint32_t reference) {
    if (command_buffer_ == VK_NULL_HANDLE) {
        return;
    }
    vkCmdSetStencilReference(command_buffer_, VK_STENCIL_FACE_FRONT_AND_BACK,
                             reference);
}
void VulkanCommandBuffer::setScissors(
    std::span<const Rect2D> scissors) {
    if (command_buffer_ == VK_NULL_HANDLE || scissors.empty()) {
        return;
    }
    std::vector<VkRect2D> converted;
    converted.reserve(scissors.size());
    for (const Rect2D& scissor : scissors) {
        VkRect2D vk_scissor{};
        vk_scissor.offset.x = scissor.x;
        vk_scissor.offset.y = scissor.y;
        vk_scissor.extent.width = scissor.width;
        vk_scissor.extent.height = scissor.height;
        converted.push_back(vk_scissor);
    }
    vkCmdSetScissor(command_buffer_, 0,
                    static_cast<uint32_t>(converted.size()),
                    converted.data());
}

void VulkanCommandBuffer::debugMarkerBegin(const char* name,
                                           glm::vec4 color) {
    (void)name;
    (void)color;
}

void VulkanCommandBuffer::debugMarkerEnd() {}

EscapeHatch VulkanCommandBuffer::escapeHatch() noexcept {
    return EscapeHatch(reinterpret_cast<NativeCommandBuffer>(command_buffer_),
                       reinterpret_cast<NativeDevice>(device_));
}

}  // namespace loom::detail
