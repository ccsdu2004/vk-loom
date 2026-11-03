#include "VulkanCommandBuffer.h"

#include "VulkanPipelineCache.h"

#include <loom/Material.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/ResourceFactory.h>

#include <algorithm>
#include <cstring>

namespace loom::detail {

VulkanCommandBuffer::VulkanCommandBuffer(VkCommandBuffer command_buffer,
                                         VkDevice device,
                                         VulkanPipelineCache* pipeline_cache) noexcept
    : command_buffer_(command_buffer),
      device_(device),
      pipeline_cache_(pipeline_cache) {}

void VulkanCommandBuffer::bindVertexBuffer(uint32_t binding,
                                           BufferHandle buffer,
                                           uint64_t offset) {
    if (command_buffer_ == VK_NULL_HANDLE || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    const VkDeviceSize vk_offset = offset;
    vkCmdBindVertexBuffers(command_buffer_, binding, 1, &vk_buffer,
                           &vk_offset);
}

void VulkanCommandBuffer::bindIndexBuffer(BufferHandle buffer,
                                          uint64_t offset) {
    if (command_buffer_ == VK_NULL_HANDLE || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    vkCmdBindIndexBuffer(command_buffer_, vk_buffer, offset,
                         VK_INDEX_TYPE_UINT32);
}

void VulkanCommandBuffer::bindMaterial(MaterialHandle material) {
    (void)material;
    pipeline_bound_ = false;
}

void VulkanCommandBuffer::bindMaterial(MaterialHandle material,
                                       const VertexLayout& layout) {
    pipeline_bound_ = false;
    if (command_buffer_ == VK_NULL_HANDLE || !material ||
        pipeline_cache_ == nullptr) {
        return;
    }

    const Material& material_ref = *material.get();
    const MaterialGpuData& gpu =
        ResourceFactory::materialGpuData(material_ref);
    const VkPipeline pipeline =
        pipeline_cache_->getOrCreate(gpu, layout, depth_attachment_);
    if (pipeline == VK_NULL_HANDLE) {
        return;
    }

    vkCmdBindPipeline(command_buffer_, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      pipeline);

    const std::span<const Material::Binding> bindings =
        material_ref.bindings();
    for (const Material::Binding& binding : bindings) {
        if (binding.uniform_data.empty()) {
            continue;
        }
        for (const MaterialUniformBuffer& uniform : gpu.uniform_buffers) {
            if (uniform.binding != binding.binding ||
                uniform.mapped == nullptr) {
                continue;
            }
            const size_t copy_size =
                std::min<size_t>(binding.uniform_data.size(),
                                 static_cast<size_t>(uniform.size));
            std::memcpy(uniform.mapped, binding.uniform_data.data(), copy_size);
            break;
        }
    }

    const auto descriptor_set =
        reinterpret_cast<VkDescriptorSet>(gpu.descriptor_set);
    if (descriptor_set != VK_NULL_HANDLE) {
        const auto pipeline_layout =
            reinterpret_cast<VkPipelineLayout>(gpu.pipeline_layout);
        vkCmdBindDescriptorSets(command_buffer_,
                                VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipeline_layout, 0, 1, &descriptor_set, 0,
                                nullptr);
    }

    pipeline_bound_ = true;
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
