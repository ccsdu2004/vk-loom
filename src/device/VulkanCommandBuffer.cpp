#include "VulkanCommandBuffer.h"

#include <loom/Material.h>

namespace loom::detail {

VulkanCommandBuffer::VulkanCommandBuffer(VkCommandBuffer command_buffer,
                                         VkDevice device) noexcept
    : command_buffer_(command_buffer), device_(device) {}

void VulkanCommandBuffer::bindVertexBuffer(uint32_t binding,
                                           BufferHandle buffer,
                                           uint64_t offset) {
    (void)binding;
    (void)buffer;
    (void)offset;
}

void VulkanCommandBuffer::bindIndexBuffer(BufferHandle buffer,
                                          uint64_t offset) {
    (void)buffer;
    (void)offset;
}

void VulkanCommandBuffer::bindMaterial(MaterialHandle material) {
    pipeline_bound_ = material && material.get()->pipeline();
}

void VulkanCommandBuffer::draw(uint32_t vertex_count, uint32_t instance_count,
                               uint32_t first_vertex,
                               uint32_t first_instance) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_) {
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
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_) {
        return;
    }
    vkCmdDrawIndexed(command_buffer_, index_count, instance_count,
                     first_index, vertex_offset, first_instance);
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
