#pragma once

#include <loom/internal/ResourceFactory.h>
#include <loom/MeshData.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <map>
#include <tuple>
#include <utility>

namespace loom::detail {

class VulkanContext;

class VulkanPipelineCache {
public:
    explicit VulkanPipelineCache(VulkanContext& context);
    ~VulkanPipelineCache();

    VulkanPipelineCache(const VulkanPipelineCache&) = delete;
    VulkanPipelineCache& operator=(const VulkanPipelineCache&) = delete;

    VkPipeline getOrCreate(const MaterialGpuData& material,
                           const VertexLayout& layout, bool has_depth,
                           VkFormat depth_format);
    VkPipeline getOrCreateCompute(void* shader_module,
                                  void* pipeline_layout);
    void removeMaterial(const void* material_key);

private:
    static uint64_t hashLayout(const VertexLayout& layout) noexcept;
    static VkFormat toVulkanFormat(VertexFormat format) noexcept;
    static VkCullModeFlags toVulkanCull(CullMode mode) noexcept;
    VkPipeline createPipeline(const MaterialGpuData& material,
                              const VertexLayout& layout, bool has_depth,
                              VkFormat depth_format);
    VkPipeline createComputePipeline(void* shader_module,
                                     void* pipeline_layout);

    using PipelineKey =
        std::tuple<const void*, uint64_t, bool, VkFormat>;
    using ComputePipelineKey = std::tuple<const void*, const void*>;

    VulkanContext& context_;
    std::map<PipelineKey, VkPipeline> pipelines_;
    std::map<ComputePipelineKey, VkPipeline> compute_pipelines_;
    VkPipelineCache cache_ = VK_NULL_HANDLE;
};

}  // namespace loom::detail
