#include "VulkanComputePipeline.h"

#include "VulkanContext.h"
#include "VulkanPipelineCache.h"

#include <map>
#include <utility>

namespace loom::detail {
namespace {

VkDescriptorPoolSize poolSize(VkDescriptorType type, uint32_t count) {
    VkDescriptorPoolSize size{};
    size.type = type;
    size.descriptorCount = count;
    return size;
}

}  // namespace

VulkanComputePipeline::~VulkanComputePipeline() {
    if (device_ != VK_NULL_HANDLE) {
        destroy(device_, shader_module_, descriptor_set_layout_,
                pipeline_layout_, descriptor_pool_);
    }
}

void VulkanComputePipeline::destroy(
    VkDevice device, VkShaderModule& shader_module,
    VkDescriptorSetLayout& set_layout, VkPipelineLayout& pipeline_layout,
    VkDescriptorPool& descriptor_pool) noexcept {
    if (descriptor_pool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
        descriptor_pool = VK_NULL_HANDLE;
    }
    if (pipeline_layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
        pipeline_layout = VK_NULL_HANDLE;
    }
    if (set_layout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, set_layout, nullptr);
        set_layout = VK_NULL_HANDLE;
    }
    if (shader_module != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, shader_module, nullptr);
        shader_module = VK_NULL_HANDLE;
    }
}

Expected<std::unique_ptr<VulkanComputePipeline>, Error>
VulkanComputePipeline::create(VulkanContext& context,
                              std::span<const std::byte> spirv,
                              std::span<const ComputeBinding> bindings,
                              VulkanPipelineCache& pipeline_cache,
                              uint32_t push_constant_size) {
    const VkDevice device = context.device();
    if (device == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanComputePipeline::create: device is not ready"};
    }
    if (spirv.empty() || (spirv.size() % 4) != 0) {
        return Error{Error::Code::ShaderCompileFailed,
                     "VulkanComputePipeline::create: invalid SPIR-V"};
    }

    std::unique_ptr<VulkanComputePipeline> pipeline(new VulkanComputePipeline());
    pipeline->device_ = device;

    VkShaderModuleCreateInfo module_info{};
    module_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    module_info.codeSize = spirv.size();
    module_info.pCode = reinterpret_cast<const uint32_t*>(spirv.data());
    VkResult result = vkCreateShaderModule(device, &module_info, nullptr,
                                           &pipeline->shader_module_);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::ShaderCompileFailed,
                     "VulkanComputePipeline::create: vkCreateShaderModule "
                     "failed"};
    }

    std::vector<VkDescriptorSetLayoutBinding> layout_bindings;
    std::map<VkDescriptorType, uint32_t> counts;
    layout_bindings.reserve(bindings.size());
    for (const ComputeBinding& binding : bindings) {
        VkDescriptorSetLayoutBinding layout_binding{};
        layout_binding.binding = binding.binding;
        layout_binding.descriptorType = binding.descriptor_type;
        layout_binding.descriptorCount = 1;
        layout_binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        layout_bindings.push_back(layout_binding);
        ++counts[binding.descriptor_type];
    }

    VkDescriptorSetLayoutCreateInfo set_layout_info{};
    set_layout_info.sType =
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set_layout_info.bindingCount =
        static_cast<uint32_t>(layout_bindings.size());
    set_layout_info.pBindings =
        layout_bindings.empty() ? nullptr : layout_bindings.data();
    result = vkCreateDescriptorSetLayout(device, &set_layout_info, nullptr,
                                         &pipeline->descriptor_set_layout_);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanComputePipeline::create: "
                     "vkCreateDescriptorSetLayout failed"};
    }

    VkPushConstantRange push_constants{};
    push_constants.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    push_constants.offset = 0;
    push_constants.size = push_constant_size;

    VkPipelineLayoutCreateInfo pipeline_layout_info{};
    pipeline_layout_info.sType =
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipeline_layout_info.setLayoutCount = 1;
    pipeline_layout_info.pSetLayouts = &pipeline->descriptor_set_layout_;
    pipeline_layout_info.pushConstantRangeCount =
        push_constant_size == 0 ? 0u : 1u;
    pipeline_layout_info.pPushConstantRanges =
        push_constant_size == 0 ? nullptr : &push_constants;
    result = vkCreatePipelineLayout(device, &pipeline_layout_info, nullptr,
                                    &pipeline->pipeline_layout_);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanComputePipeline::create: "
                     "vkCreatePipelineLayout failed"};
    }

    if (!counts.empty()) {
        std::vector<VkDescriptorPoolSize> pool_sizes;
        pool_sizes.reserve(counts.size());
        for (const auto& [type, count] : counts) {
            pool_sizes.push_back(poolSize(type, count));
        }

        VkDescriptorPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool_info.maxSets = 1;
        pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
        pool_info.pPoolSizes = pool_sizes.data();
        result = vkCreateDescriptorPool(device, &pool_info, nullptr,
                                        &pipeline->descriptor_pool_);
        if (result != VK_SUCCESS) {
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanComputePipeline::create: "
                         "vkCreateDescriptorPool failed"};
        }

        VkDescriptorSetAllocateInfo allocate_info{};
        allocate_info.sType =
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate_info.descriptorPool = pipeline->descriptor_pool_;
        allocate_info.descriptorSetCount = 1;
        allocate_info.pSetLayouts = &pipeline->descriptor_set_layout_;
        result = vkAllocateDescriptorSets(device, &allocate_info,
                                          &pipeline->descriptor_set_);
        if (result != VK_SUCCESS) {
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanComputePipeline::create: "
                         "vkAllocateDescriptorSets failed"};
        }
    }

    pipeline->pipeline_ = pipeline_cache.getOrCreateCompute(
        reinterpret_cast<void*>(pipeline->shader_module_),
        reinterpret_cast<void*>(pipeline->pipeline_layout_));
    if (pipeline->pipeline_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanComputePipeline::create: "
                     "vkCreateComputePipelines failed"};
    }

    return pipeline;
}

bool VulkanComputePipeline::writeBuffers(
    std::span<const ComputeBufferBinding> buffers) {
    if (device_ == VK_NULL_HANDLE || descriptor_set_ == VK_NULL_HANDLE) {
        return false;
    }

    std::vector<VkDescriptorBufferInfo> infos;
    std::vector<VkWriteDescriptorSet> writes;
    infos.reserve(buffers.size());
    writes.reserve(buffers.size());
    for (const ComputeBufferBinding& binding : buffers) {
        VkDescriptorBufferInfo info{};
        info.buffer = binding.buffer;
        info.offset = binding.offset;
        info.range = binding.range;
        infos.push_back(info);

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptor_set_;
        write.dstBinding = binding.binding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = nullptr;
        writes.push_back(write);
    }
    for (size_t index = 0; index < writes.size(); ++index) {
        writes[index].pBufferInfo = &infos[index];
    }

    vkUpdateDescriptorSets(device_, static_cast<uint32_t>(writes.size()),
                           writes.data(), 0, nullptr);
    return true;
}

void VulkanComputePipeline::bind(VkCommandBuffer command_buffer) const noexcept {
    if (command_buffer == VK_NULL_HANDLE || pipeline_ == VK_NULL_HANDLE) {
        return;
    }
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                      pipeline_);
    if (descriptor_set_ != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                                pipeline_layout_, 0, 1, &descriptor_set_, 0,
                                nullptr);
    }
}

void VulkanComputePipeline::dispatch(VkCommandBuffer command_buffer,
                                     uint32_t group_count_x,
                                     uint32_t group_count_y,
                                     uint32_t group_count_z) const noexcept {
    if (command_buffer == VK_NULL_HANDLE || pipeline_ == VK_NULL_HANDLE) {
        return;
    }
    vkCmdDispatch(command_buffer, group_count_x, group_count_y,
                  group_count_z);
}

}  // namespace loom::detail
