#include "VulkanMaterialDescriptors.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace loom::detail {

Expected<MaterialDescriptorLayout, Error> createMaterialDescriptorLayout(
    VulkanContext& context, const MaterialDesc& desc,
    VkShaderStageFlags descriptor_stages, bool use_push_descriptors) {
    const VkDevice device = context.device();

    MaterialDescriptorLayout result;
    auto& bindings = result.bindings;
    bindings.reserve(desc.uniform_buffers.size() + desc.storage_buffers.size() +
                     desc.image_views.size());

    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = uniform.binding;
        binding.descriptorType =
            use_push_descriptors ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                 : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        binding.descriptorCount = 1;
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
    }
    for (const StorageBufferDesc& storage : desc.storage_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = storage.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
    }
    for (const UniformTexelBufferDesc& texel : desc.uniform_texel_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = texel.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
    }
    for (const StorageTexelBufferDesc& texel : desc.storage_texel_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = texel.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
    }
    bool has_runtime_array = false;
    bool has_update_after_bind = false;
    const bool update_after_bind_supported =
        context.supportsDescriptorUpdateAfterBind();
    std::vector<VkDescriptorBindingFlags> binding_flags;
    binding_flags.reserve(bindings.size() + desc.image_views.size());
    binding_flags.resize(bindings.size(), 0);
    for (const ImageViewDesc& image : desc.image_views) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = image.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        const bool runtime =
            image.runtime_array && context.supportsRuntimeDescriptorArray();
        if (runtime) {
            has_runtime_array = true;
            binding.descriptorCount = std::max(1u, image.max_descriptors);
        } else {
            binding.descriptorCount =
                image.descriptor_count == 0 ? 1 : image.descriptor_count;
        }
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
        VkDescriptorBindingFlags flags =
            runtime ? VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT : 0;
        if (runtime && update_after_bind_supported) {
            flags |= VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
            has_update_after_bind = true;
        }
        binding_flags.push_back(flags);
    }
    for (const StorageImageDesc& image : desc.storage_images) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = image.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        const bool runtime =
            image.runtime_array && context.supportsRuntimeDescriptorArray();
        if (runtime) {
            has_runtime_array = true;
            binding.descriptorCount = std::max(1u, image.max_descriptors);
        } else {
            binding.descriptorCount = 1;
        }
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
        VkDescriptorBindingFlags flags =
            runtime ? VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT : 0;
        if (runtime && update_after_bind_supported) {
            flags |= VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
            has_update_after_bind = true;
        }
        binding_flags.push_back(flags);
    }
    for (const InputAttachmentDesc& input : desc.input_attachments) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = input.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings.push_back(binding);
        binding_flags.push_back(0);
    }

    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    if (use_push_descriptors) {
        layout_info.flags =
            VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    }
    if (has_update_after_bind) {
        layout_info.flags |=
            VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    }
    VkDescriptorSetLayoutBindingFlagsCreateInfo binding_flags_info{};
    if (has_runtime_array) {
        binding_flags_info.sType =
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        binding_flags_info.bindingCount =
            static_cast<uint32_t>(binding_flags.size());
        binding_flags_info.pBindingFlags = binding_flags.data();
        layout_info.pNext = &binding_flags_info;
    }
    layout_info.bindingCount = static_cast<uint32_t>(bindings.size());
    layout_info.pBindings = bindings.empty() ? nullptr : bindings.data();

    VkDescriptorSetLayout descriptor_set_layout = VK_NULL_HANDLE;
    const VkResult vk_result = vkCreateDescriptorSetLayout(
        device, &layout_info, nullptr, &descriptor_set_layout);
    if (vk_result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkCreateDescriptorSetLayout failed"};
    }
    result.layout = descriptor_set_layout;
    result.has_update_after_bind = has_update_after_bind;

    if (!bindings.empty() && !use_push_descriptors) {
        uint32_t uniform_count = 0;
        uint32_t storage_count = 0;
        uint32_t image_count = 0;
        uint32_t uniform_texel_count = 0;
        uint32_t storage_texel_count = 0;
        uint32_t input_attachment_count = 0;
        uint32_t storage_image_count = 0;
        for (const VkDescriptorSetLayoutBinding& binding : bindings) {
            if (binding.descriptorType ==
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC) {
                uniform_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
                storage_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) {
                uniform_texel_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER) {
                storage_texel_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT) {
                input_attachment_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) {
                storage_image_count += binding.descriptorCount;
            } else {
                image_count += binding.descriptorCount;
            }
        }

        auto& pool_sizes = result.descriptor_pool_sizes;
        pool_sizes.reserve(7);
        if (uniform_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC),
                uniform_count});
        }
        if (storage_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER),
                storage_count});
        }
        if (uniform_texel_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER),
                uniform_texel_count});
        }
        if (storage_texel_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER),
                storage_texel_count});
        }
        if (input_attachment_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT),
                input_attachment_count});
        }
        if (storage_image_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE),
                storage_image_count});
        }
        if (image_count > 0) {
            pool_sizes.push_back(MaterialDescriptorPoolSize{
                static_cast<uint32_t>(
                    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER),
                image_count});
        }
    }

    return result;
}

Expected<MaterialDescriptorAllocation, Error> allocateMaterialDescriptors(
    VkDevice device, VkDescriptorSetLayout layout,
    const std::vector<VkDescriptorSetLayoutBinding>& bindings,
    const std::vector<MaterialDescriptorPoolSize>& descriptor_pool_sizes,
    bool has_update_after_bind, bool use_push_descriptors,
    const std::vector<BufferAllocation>& uniform_allocations,
    const std::vector<UniformBufferDesc>& uniform_buffers) {
    MaterialDescriptorAllocation result;
    if (bindings.empty() || use_push_descriptors) {
        return result;
    }

    std::vector<VkDescriptorPoolSize> pool_sizes;
    pool_sizes.reserve(descriptor_pool_sizes.size());
    for (const MaterialDescriptorPoolSize& size : descriptor_pool_sizes) {
        pool_sizes.push_back(VkDescriptorPoolSize{
            static_cast<VkDescriptorType>(size.type),
            size.count * kMaterialDescriptorSetPageSize});
    }

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    if (has_update_after_bind) {
        pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    }
    pool_info.maxSets = kMaterialDescriptorSetPageSize;
    pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
    pool_info.pPoolSizes = pool_sizes.data();

    VkResult vk_result = vkCreateDescriptorPool(device, &pool_info, nullptr,
                                                &result.pool);
    if (vk_result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkCreateDescriptorPool failed"};
    }

    VkDescriptorSetAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocate_info.descriptorPool = result.pool;
    allocate_info.descriptorSetCount = 1;
    allocate_info.pSetLayouts = &layout;

    vk_result =
        vkAllocateDescriptorSets(device, &allocate_info, &result.set);
    if (vk_result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device, result.pool, nullptr);
        result.pool = VK_NULL_HANDLE;
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkAllocateDescriptorSets failed"};
    }

    if (!uniform_allocations.empty()) {
        std::vector<VkDescriptorBufferInfo> buffer_infos;
        std::vector<VkWriteDescriptorSet> writes;
        buffer_infos.reserve(uniform_allocations.size());
        writes.reserve(uniform_allocations.size());
        for (size_t index = 0; index < uniform_allocations.size(); ++index) {
            VkDescriptorBufferInfo info{};
            info.buffer = uniform_allocations[index].buffer;
            info.offset = 0;
            info.range = uniform_buffers[index].size;
            buffer_infos.push_back(info);

            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = result.set;
            write.dstBinding = uniform_buffers[index].binding;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            write.pBufferInfo = nullptr;
            writes.push_back(write);
        }
        for (size_t index = 0; index < writes.size(); ++index) {
            writes[index].pBufferInfo = &buffer_infos[index];
        }
        vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()),
                               writes.data(), 0, nullptr);
    }

    return result;
}

}  // namespace loom::detail
