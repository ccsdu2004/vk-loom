#pragma once

#include <loom/internal/ResourceFactory.h>
#include <loom/MeshData.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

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
                           VkFormat depth_format,
                           std::span<const VkFormat> color_formats,
                           VkRenderPass render_pass = VK_NULL_HANDLE,
                           uint32_t subpass_index = 0);
    VkPipeline getOrCreateCompute(void* shader_module,
                                  void* pipeline_layout);
    void removeMaterial(const void* material_key);

    Expected<void, Error> loadFromFile(const std::string& path);
    Expected<void, Error> saveToFile(const std::string& path) const;
    size_t pipelineCount() const noexcept;
    size_t cacheSize() const;

private:
    static uint64_t hashLayout(const VertexLayout& layout) noexcept;
    VkPipeline createPipeline(const MaterialGpuData& material,
                              const VertexLayout& layout, bool has_depth,
                              VkFormat depth_format,
                              std::span<const VkFormat> color_formats,
                              VkRenderPass render_pass,
                              uint32_t subpass_index);
    VkPipeline createComputePipeline(void* shader_module,
                                     void* pipeline_layout);
    VkRenderPass getOrCreateRenderPass(VkFormat color_format,
                                       VkFormat depth_format, bool has_color,
                                       bool has_depth,
                                       const std::vector<VkFormat>&
                                           input_formats);

    using PipelineKey =
        std::tuple<const void*, uint64_t, bool, VkFormat,
                   std::vector<VkFormat>, VkRenderPass, uint32_t>;
    using ComputePipelineKey = std::tuple<const void*, const void*>;
    using RenderPassKey =
        std::tuple<VkFormat, VkFormat, bool, bool, std::vector<VkFormat>>;

    VulkanContext& context_;
    std::map<PipelineKey, VkPipeline> pipelines_;
    std::map<ComputePipelineKey, VkPipeline> compute_pipelines_;
    std::map<RenderPassKey, VkRenderPass> render_passes_;
    VkPipelineCache cache_ = VK_NULL_HANDLE;
    mutable std::mutex mutex_;
};

}  // namespace loom::detail
