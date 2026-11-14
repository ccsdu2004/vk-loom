#pragma once

#include <loom/internal/Buffer.h>
#include <loom/internal/GpuDriven.h>

#include "VulkanContext.h"

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace loom::detail {

class VulkanComputePipeline;
class VulkanPipelineCache;

class VulkanGpuDrivenBackend final : public GpuDrivenBackend {
public:
    VulkanGpuDrivenBackend(VulkanContext& context,
                           VulkanPipelineCache& pipeline_cache) noexcept;
    ~VulkanGpuDrivenBackend() override;

    VulkanGpuDrivenBackend(const VulkanGpuDrivenBackend&) = delete;
    VulkanGpuDrivenBackend& operator=(const VulkanGpuDrivenBackend&) = delete;

    bool ready() const noexcept override;

    const GpuDrivenFrame& recordCull(
        CommandBuffer& command_buffer, std::span<const RenderItem> items,
        const FrameParams& params, const FrameContext& frame) override;

    bool readbackCull(GpuDrivenReadback& result) override;

private:
    static constexpr uint32_t kIndirectStride = 20;
    static constexpr uint32_t kMaxFrames = 2;

    // Must stay in sync with `CullItem` in shaders/gpu_cull.comp. std430
    // rounds the struct stride up to 16 bytes, so the explicit padding keeps
    // the C++ and shader layouts identical.
    struct CullItem {
        float    bounds_min[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float    bounds_max[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        uint32_t index_count = 0;
        uint32_t vertex_count = 0;
        uint32_t first_index = 0;
        int32_t  vertex_offset = 0;
        uint32_t always_visible = 0;
        // Non-zero only on the first item of a consecutive run that can be
        // merged into one multi-instance indirect command.
        uint32_t run_length = 1;
        uint32_t run_leader = 1;
        uint32_t padding[1] = {0};
    };

    struct FrameResources {
        BufferAllocation items;
        BufferAllocation commands;
        BufferAllocation planes;
        BufferAllocation visible;
        BufferAllocation counter;

        std::unique_ptr<Buffer> commands_token;
        std::unique_ptr<Buffer> visible_token;
        std::unique_ptr<VulkanComputePipeline> pipeline;

        uint32_t       capacity = 0;
        GpuDrivenFrame frame;
    };

    bool ensureCapacity(uint32_t slot, uint32_t item_count);
    bool ensurePipeline(uint32_t slot);
    void destroyFrame(FrameResources& resources) noexcept;
    void writeDescriptors(uint32_t slot);

    static std::array<std::array<float, 4>, 6> extractPlanes(
        const glm::mat4& clip);

    VulkanContext&       context_;
    VulkanPipelineCache& pipeline_cache_;
    std::array<FrameResources, kMaxFrames> frames_;
    GpuDrivenFrame       invalid_;
    uint32_t             last_slot_ = 0;
    uint32_t             last_item_count_ = 0;
    bool                 last_valid_ = false;
    bool                 use_first_instance_ = false;
};

}  // namespace loom::detail
