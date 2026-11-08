#include "VulkanMaterial.h"

#include "VulkanContext.h"

#include <cstring>
#include <fstream>
#include <utility>
#include <vector>

namespace loom::detail {
namespace {

Expected<std::vector<std::byte>, Error> readSpirv(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return Error{Error::Code::ShaderFileNotFound,
                     "create_material: cannot open shader '" + path + "'"};
    }

    const std::streamsize size = file.tellg();
    if (size <= 0 || (size % 4) != 0) {
        return Error{Error::Code::ShaderCompileFailed,
                     "create_material: shader '" + path +
                         "' is not valid SPIR-V"};
    }

    std::vector<std::byte> bytes(static_cast<size_t>(size));
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return Error{Error::Code::ShaderFileNotFound,
                     "create_material: cannot read shader '" + path + "'"};
    }
    return bytes;
}

Expected<VkShaderModule, Error> createShaderModule(
    VkDevice device, const std::vector<std::byte>& bytes,
    const std::string& path) {
    VkShaderModuleCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    create_info.codeSize = bytes.size();
    create_info.pCode = reinterpret_cast<const uint32_t*>(bytes.data());

    VkShaderModule module = VK_NULL_HANDLE;
    const VkResult result =
        vkCreateShaderModule(device, &create_info, nullptr, &module);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::ShaderCompileFailed,
                     "create_material: vkCreateShaderModule failed for '" +
                         path + "'"};
    }
    return module;
}

VkBuffer toBuffer(void* handle) noexcept {
    return reinterpret_cast<VkBuffer>(handle);
}

VkDeviceMemory toMemory(void* handle) noexcept {
    return reinterpret_cast<VkDeviceMemory>(handle);
}

}  // namespace

Expected<MaterialGpuData, Error> createVulkanMaterial(
    VulkanContext& context, const MaterialDesc& desc,
    std::weak_ptr<VulkanContext> lifetime) {
    const VkDevice device = context.device();
    if (device == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: device is not ready"};
    }

    auto vertex_code = readSpirv(desc.vertex_shader);
    if (!vertex_code) {
        return vertex_code.error();
    }
    auto fragment_code = readSpirv(desc.fragment_shader);
    if (!fragment_code) {
        return fragment_code.error();
    }

    auto vertex_module =
        createShaderModule(device, *vertex_code, desc.vertex_shader);
    if (!vertex_module) {
        return vertex_module.error();
    }
    auto fragment_module =
        createShaderModule(device, *fragment_code, desc.fragment_shader);
    if (!fragment_module) {
        vkDestroyShaderModule(device, *vertex_module, nullptr);
        return fragment_module.error();
    }

    std::vector<VkDescriptorSetLayoutBinding> bindings;
    std::vector<VkDescriptorPoolSize> pool_sizes;
    bindings.reserve(desc.uniform_buffers.size() + desc.storage_buffers.size() +
                     desc.image_views.size());

    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = uniform.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings.push_back(binding);
    }
    for (const StorageBufferDesc& storage : desc.storage_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = storage.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings.push_back(binding);
    }
    for (const ImageViewDesc& image : desc.image_views) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = image.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binding.descriptorCount = 1;
        binding.stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings.push_back(binding);
    }

    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.bindingCount = static_cast<uint32_t>(bindings.size());
    layout_info.pBindings = bindings.empty() ? nullptr : bindings.data();

    VkDescriptorSetLayout descriptor_set_layout = VK_NULL_HANDLE;
    VkResult result = vkCreateDescriptorSetLayout(
        device, &layout_info, nullptr, &descriptor_set_layout);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device, *vertex_module, nullptr);
        vkDestroyShaderModule(device, *fragment_module, nullptr);
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkCreateDescriptorSetLayout failed"};
    }

    std::vector<VkPushConstantRange> push_constant_ranges;
    push_constant_ranges.reserve(desc.push_constants.size());
    for (const PushConstantRangeDesc& range : desc.push_constants) {
        VkPushConstantRange vk_range{};
        vk_range.stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        vk_range.offset = range.offset;
        vk_range.size = range.size;
        push_constant_ranges.push_back(vk_range);
    }

    VkPipelineLayoutCreateInfo pipeline_layout_info{};
    pipeline_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipeline_layout_info.setLayoutCount = 1;
    pipeline_layout_info.pSetLayouts = &descriptor_set_layout;
    pipeline_layout_info.pushConstantRangeCount =
        static_cast<uint32_t>(push_constant_ranges.size());
    pipeline_layout_info.pPushConstantRanges =
        push_constant_ranges.empty() ? nullptr : push_constant_ranges.data();

    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    result = vkCreatePipelineLayout(device, &pipeline_layout_info, nullptr,
                                    &pipeline_layout);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device, descriptor_set_layout, nullptr);
        vkDestroyShaderModule(device, *vertex_module, nullptr);
        vkDestroyShaderModule(device, *fragment_module, nullptr);
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkCreatePipelineLayout failed"};
    }

    std::vector<BufferAllocation> uniform_allocations;
    uniform_allocations.reserve(desc.uniform_buffers.size());
    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        auto allocation = context.createMappedBuffer(
            uniform.size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        if (!allocation) {
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            vkDestroyShaderModule(device, *vertex_module, nullptr);
            vkDestroyShaderModule(device, *fragment_module, nullptr);
            return allocation.error();
        }
        std::memset(allocation->mapped, 0,
                    static_cast<size_t>(allocation->size));
        uniform_allocations.push_back(*allocation);
    }

    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    VkDescriptorSet descriptor_set = VK_NULL_HANDLE;
    if (!bindings.empty()) {
        uint32_t uniform_count = 0;
        uint32_t storage_count = 0;
        uint32_t image_count = 0;
        for (const VkDescriptorSetLayoutBinding& binding : bindings) {
            if (binding.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
                ++uniform_count;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
                ++storage_count;
            } else {
                ++image_count;
            }
        }

        if (uniform_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                     uniform_count});
        }
        if (storage_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                     storage_count});
        }
        if (image_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                     image_count});
        }

        VkDescriptorPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool_info.maxSets = 1;
        pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
        pool_info.pPoolSizes = pool_sizes.data();

        result = vkCreateDescriptorPool(device, &pool_info, nullptr,
                                        &descriptor_pool);
        if (result != VK_SUCCESS) {
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            vkDestroyShaderModule(device, *vertex_module, nullptr);
            vkDestroyShaderModule(device, *fragment_module, nullptr);
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: vkCreateDescriptorPool failed"};
        }

        VkDescriptorSetAllocateInfo allocate_info{};
        allocate_info.sType =
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate_info.descriptorPool = descriptor_pool;
        allocate_info.descriptorSetCount = 1;
        allocate_info.pSetLayouts = &descriptor_set_layout;

        result = vkAllocateDescriptorSets(device, &allocate_info,
                                          &descriptor_set);
        if (result != VK_SUCCESS) {
            vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            vkDestroyShaderModule(device, *vertex_module, nullptr);
            vkDestroyShaderModule(device, *fragment_module, nullptr);
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: vkAllocateDescriptorSets failed"};
        }

        if (!uniform_allocations.empty()) {
            std::vector<VkDescriptorBufferInfo> buffer_infos;
            std::vector<VkWriteDescriptorSet> writes;
            buffer_infos.reserve(uniform_allocations.size());
            writes.reserve(uniform_allocations.size());
            for (size_t index = 0; index < uniform_allocations.size();
                 ++index) {
                VkDescriptorBufferInfo info{};
                info.buffer = uniform_allocations[index].buffer;
                info.offset = 0;
                info.range = uniform_allocations[index].size;
                buffer_infos.push_back(info);

                VkWriteDescriptorSet write{};
                write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                write.dstSet = descriptor_set;
                write.dstBinding = desc.uniform_buffers[index].binding;
                write.descriptorCount = 1;
                write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                write.pBufferInfo = nullptr;
                writes.push_back(write);
            }
            for (size_t index = 0; index < writes.size(); ++index) {
                writes[index].pBufferInfo = &buffer_infos[index];
            }
            vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()),
                                   writes.data(), 0, nullptr);
        }
    }

    VkSampler sampler = VK_NULL_HANDLE;
    if (!desc.image_views.empty()) {
        VkSamplerCreateInfo sampler_info{};
        sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler_info.magFilter = VK_FILTER_LINEAR;
        sampler_info.minFilter = VK_FILTER_LINEAR;
        sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sampler_info.maxLod = VK_LOD_CLAMP_NONE;

        result = vkCreateSampler(device, &sampler_info, nullptr, &sampler);
        if (result != VK_SUCCESS) {
            if (descriptor_pool != VK_NULL_HANDLE) {
                vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
            }
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            vkDestroyShaderModule(device, *vertex_module, nullptr);
            vkDestroyShaderModule(device, *fragment_module, nullptr);
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: vkCreateSampler failed"};
        }
    }

    MaterialGpuData gpu;
    gpu.vertex_shader = reinterpret_cast<void*>(*vertex_module);
    gpu.fragment_shader = reinterpret_cast<void*>(*fragment_module);
    gpu.descriptor_set_layout =
        reinterpret_cast<void*>(descriptor_set_layout);
    gpu.pipeline_layout = reinterpret_cast<void*>(pipeline_layout);
    gpu.descriptor_pool = reinterpret_cast<void*>(descriptor_pool);
    gpu.descriptor_set = reinterpret_cast<void*>(descriptor_set);
    gpu.sampler = reinterpret_cast<void*>(sampler);
    gpu.requires_depth = desc.requires_depth;
    gpu.depth_test = desc.depth_test;
    gpu.depth_write = desc.depth_write;
    gpu.blend_mode = static_cast<uint32_t>(desc.blend_mode);
    gpu.cull_mode = static_cast<uint32_t>(desc.cull_mode);

    for (size_t index = 0; index < uniform_allocations.size(); ++index) {
        MaterialUniformBuffer uniform;
        uniform.binding = desc.uniform_buffers[index].binding;
        uniform.buffer = reinterpret_cast<void*>(uniform_allocations[index].buffer);
        uniform.memory = reinterpret_cast<void*>(uniform_allocations[index].memory);
        uniform.mapped = uniform_allocations[index].mapped;
#if defined(LOOM_VMA_FOUND)
        uniform.vma_allocation = reinterpret_cast<void*>(
            uniform_allocations[index].vma_allocation);
#endif
        uniform.size = uniform_allocations[index].size;
        gpu.uniform_buffers.push_back(uniform);
    }

    gpu.destroy = [lifetime, vertex_shader = gpu.vertex_shader,
                   fragment_shader = gpu.fragment_shader,
                   descriptor_set_layout = gpu.descriptor_set_layout,
                   pipeline_layout = gpu.pipeline_layout,
                   descriptor_pool = gpu.descriptor_pool,
                   sampler = gpu.sampler,
                   uniform_buffers = gpu.uniform_buffers]() {
        auto context = lifetime.lock();
        if (!context) {
            return;
        }
        (void)context->waitIdle();
        const VkDevice device = context->device();
        for (const MaterialUniformBuffer& uniform : uniform_buffers) {
            BufferAllocation allocation;
            allocation.buffer = toBuffer(uniform.buffer);
            allocation.memory = toMemory(uniform.memory);
            allocation.size = uniform.size;
            allocation.mapped = uniform.mapped;
#if defined(LOOM_VMA_FOUND)
            allocation.vma_allocation =
                reinterpret_cast<VmaAllocation>(uniform.vma_allocation);
#endif
            context->destroyBuffer(allocation);
        }
        if (sampler != nullptr) {
            vkDestroySampler(device, reinterpret_cast<VkSampler>(sampler),
                             nullptr);
        }
        if (descriptor_pool != nullptr) {
            vkDestroyDescriptorPool(
                device, reinterpret_cast<VkDescriptorPool>(descriptor_pool),
                nullptr);
        }
        if (pipeline_layout != nullptr) {
            vkDestroyPipelineLayout(
                device, reinterpret_cast<VkPipelineLayout>(pipeline_layout),
                nullptr);
        }
        if (descriptor_set_layout != nullptr) {
            vkDestroyDescriptorSetLayout(
                device,
                reinterpret_cast<VkDescriptorSetLayout>(descriptor_set_layout),
                nullptr);
        }
        if (vertex_shader != nullptr) {
            vkDestroyShaderModule(
                device, reinterpret_cast<VkShaderModule>(vertex_shader),
                nullptr);
        }
        if (fragment_shader != nullptr) {
            vkDestroyShaderModule(
                device, reinterpret_cast<VkShaderModule>(fragment_shader),
                nullptr);
        }
    };

    return gpu;
}

}  // namespace loom::detail
