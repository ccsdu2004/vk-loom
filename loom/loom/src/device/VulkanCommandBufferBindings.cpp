#include "VulkanCommandBuffer.h"

#include "VulkanMaterial.h"
#include "VulkanPipelineCache.h"

#include <loom/BufferView.h>
#include <loom/Material.h>
#include <loom/QueryPool.h>
#include <loom/RecordedCommands.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <variant>
#include <vector>

namespace loom::detail {

VulkanCommandBuffer::VulkanCommandBuffer(
    VkCommandBuffer command_buffer, VkDevice device,
    VulkanPipelineCache* pipeline_cache,
    PFN_vkCmdPushDescriptorSetKHR push_descriptor_set,
    uint32_t frame_slot) noexcept
    : command_buffer_(command_buffer),
      device_(device),
      pipeline_cache_(pipeline_cache),
      push_descriptor_set_(push_descriptor_set),
      frame_slot_(frame_slot < kMaterialFrameSlots ? frame_slot : 0) {}

void VulkanCommandBuffer::reset(
    VkCommandBuffer command_buffer, VkDevice device,
    VulkanPipelineCache* pipeline_cache,
    PFN_vkCmdPushDescriptorSetKHR push_descriptor_set,
    uint32_t frame_slot) noexcept {
    command_buffer_ = command_buffer;
    device_ = device;
    pipeline_cache_ = pipeline_cache;
    push_descriptor_set_ = push_descriptor_set;
    frame_slot_ = frame_slot < kMaterialFrameSlots ? frame_slot : 0;
    pipeline_bound_ = false;
    compute_pipeline_bound_ = false;
    rendering_active_ = false;
    active_query_pool_ = VK_NULL_HANDLE;
    active_query_index_ = 0;
    depth_attachment_ = false;
    depth_format_ = VK_FORMAT_UNDEFINED;
    color_attachment_formats_.clear();
    color_sample_count_ = 1;
    active_render_pass_ = VK_NULL_HANDLE;
    active_subpass_ = 0;
    bound_vertex_.fill(BoundVertexBuffer{});
    bound_index_buffer_ = VK_NULL_HANDLE;
    bound_index_offset_ = 0;
    bound_graphics_pipeline_ = VK_NULL_HANDLE;
    bound_compute_pipeline_ = VK_NULL_HANDLE;
}

void VulkanCommandBuffer::uploadUniforms(
    const MaterialGpuData& gpu,
    std::span<const Material::BindingSnapshot> bindings, uint32_t slice) {
    if (gpu.uniform_buffers.empty() ||
        slice >= kUniformBufferSlices * kMaterialFrameSlots) {
        return;
    }

    for (const MaterialUniformBuffer& uniform : gpu.uniform_buffers) {
        if (uniform.mapped == nullptr) {
            continue;
        }
        auto* destination = static_cast<std::byte*>(uniform.mapped) +
                            static_cast<size_t>(slice) * uniform.stride;
        std::memset(destination, 0, static_cast<size_t>(uniform.size));
    }

    for (const Material::BindingSnapshot& binding : bindings) {
        if (binding.uniform_data.empty()) {
            continue;
        }
        const auto found = gpu.uniform_binding_index.find(binding.binding);
        if (found == gpu.uniform_binding_index.end()) {
            continue;
        }
        const MaterialUniformBuffer& uniform =
            gpu.uniform_buffers[found->second];
        if (uniform.mapped == nullptr) {
            continue;
        }
        const size_t copy_size = std::min<size_t>(
            binding.uniform_data.size(), static_cast<size_t>(uniform.size));
        auto* destination = static_cast<std::byte*>(uniform.mapped) +
                            static_cast<size_t>(slice) * uniform.stride;
        std::memcpy(destination, binding.uniform_data.data(), copy_size);
    }
}

void VulkanCommandBuffer::dynamicUniformOffsets(
    const MaterialGpuData& gpu, uint32_t slice,
    std::vector<uint32_t>& out) const {
    // uniform_buffers is sorted by binding at material creation, which matches
    // the order in which Vulkan consumes dynamic offsets. This avoids sorting
    // (and allocating) on every bind.
    out.resize(gpu.uniform_buffers.size());
    for (size_t index = 0; index < gpu.uniform_buffers.size(); ++index) {
        out[index] = static_cast<uint32_t>(
            static_cast<uint64_t>(slice) * gpu.uniform_buffers[index].stride);
    }
}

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
    if (binding < kMaxTrackedVertexBindings) {
        BoundVertexBuffer& bound = bound_vertex_[binding];
        if (bound.buffer == vk_buffer && bound.offset == vk_offset) {
            return;
        }
        bound.buffer = vk_buffer;
        bound.offset = vk_offset;
    }
    vkCmdBindVertexBuffers(command_buffer_, binding, 1, &vk_buffer,
                           &vk_offset);
}

void VulkanCommandBuffer::bindInstanceBuffer(uint32_t binding,
                                             BufferHandle buffer,
                                             uint64_t offset) {
    bindVertexBuffer(binding, buffer, offset);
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
    if (bound_index_buffer_ == vk_buffer && bound_index_offset_ == offset) {
        return;
    }
    bound_index_buffer_ = vk_buffer;
    bound_index_offset_ = offset;
    vkCmdBindIndexBuffer(command_buffer_, vk_buffer, offset,
                         VK_INDEX_TYPE_UINT32);
}

}  // namespace loom::detail
