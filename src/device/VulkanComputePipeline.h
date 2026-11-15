#pragma once

#include <loom/Error.h>

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace loom::detail {

class VulkanContext;
class VulkanPipelineCache;

struct ComputeBinding {
    uint32_t          binding = 0;
    VkDescriptorType  descriptor_type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
};

struct ComputeBufferBinding {
    uint32_t       binding = 0;
    VkBuffer       buffer = VK_NULL_HANDLE;
    VkDeviceSize   offset = 0;
    VkDeviceSize   range = VK_WHOLE_SIZE;
};

class VulkanComputePipeline {
public:
    ~VulkanComputePipeline();

    VulkanComputePipeline(const VulkanComputePipeline&) = delete;
    VulkanComputePipeline& operator=(const VulkanComputePipeline&) = delete;

    static Expected<std::unique_ptr<VulkanComputePipeline>, Error> create(
        VulkanContext& context, std::span<const std::byte> spirv,
        std::span<const ComputeBinding> bindings,
        VulkanPipelineCache& pipeline_cache,
        uint32_t push_constant_size = 16);

    bool writeBuffers(std::span<const ComputeBufferBinding> buffers);
    void bind(VkCommandBuffer command_buffer) const noexcept;
    void dispatch(VkCommandBuffer command_buffer, uint32_t group_count_x,
                  uint32_t group_count_y = 1,
                  uint32_t group_count_z = 1) const noexcept;

    VkPipeline pipeline() const noexcept { return pipeline_; }
    VkPipelineLayout layout() const noexcept { return pipeline_layout_; }
    VkDescriptorSet descriptorSet() const noexcept { return descriptor_set_; }

private:
    VulkanComputePipeline() = default;

    static void destroy(VkDevice device, VkShaderModule& shader_module,
                        VkDescriptorSetLayout& set_layout,
                        VkPipelineLayout& pipeline_layout,
                        VkDescriptorPool& descriptor_pool) noexcept;

    VkDevice               device_ = VK_NULL_HANDLE;
    VkShaderModule         shader_module_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout  descriptor_set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout       pipeline_layout_ = VK_NULL_HANDLE;
    VkDescriptorPool       descriptor_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet        descriptor_set_ = VK_NULL_HANDLE;
    VkPipeline             pipeline_ = VK_NULL_HANDLE;
};

}  // namespace loom::detail
