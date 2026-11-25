#pragma once

#include "VulkanContext.h"

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/internal/MaterialGpuData.h>

#include <vulkan/vulkan.h>

#include <vector>

namespace loom::detail {

// Descriptor-set layout plus the unscaled per-binding pool counts derived from
// it. Owns the VkDescriptorSetLayout when successful; the caller is responsible
// for destroying it once the pipeline layout no longer needs it.
struct MaterialDescriptorLayout {
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    std::vector<MaterialDescriptorPoolSize> descriptor_pool_sizes;
    bool has_update_after_bind = false;
};

// Builds descriptor bindings, resolves runtime-array / update-after-bind flags,
// creates the VkDescriptorSetLayout and records the base pool counts.
Expected<MaterialDescriptorLayout, Error> createMaterialDescriptorLayout(
    VulkanContext& context, const MaterialDesc& desc,
    VkShaderStageFlags descriptor_stages, bool use_push_descriptors);

// First descriptor pool and descriptor set for a material, including the
// initial uniform-buffer descriptor writes.
struct MaterialDescriptorAllocation {
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
};

// Allocates the first descriptor pool/set and writes initial uniform descriptors.
// On failure any pool created here is destroyed; the layout, uniform allocations
// and pipeline layout remain owned by the caller.
Expected<MaterialDescriptorAllocation, Error> allocateMaterialDescriptors(
    VkDevice device, VkDescriptorSetLayout layout,
    const std::vector<VkDescriptorSetLayoutBinding>& bindings,
    const std::vector<MaterialDescriptorPoolSize>& descriptor_pool_sizes,
    bool has_update_after_bind, bool use_push_descriptors,
    const std::vector<BufferAllocation>& uniform_allocations,
    const std::vector<UniformBufferDesc>& uniform_buffers);

}  // namespace loom::detail
