#pragma once

#include <loom/Renderer.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>

#include "device/VulkanCommandBuffer.h"
#include "device/VulkanContext.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace loom::detail {

// Owns the per-frame lifecycle state that used to live directly in
// Renderer::Impl: frame slots, sync objects, command pools, culling scratch,
// item transforms, pass timing, and submission. The public Renderer facade and
// resource/policy services stay in Renderer::Impl; this class only coordinates
// one frame at a time.
class FrameDriver {
public:
    explicit FrameDriver(Renderer::Impl& host) noexcept;
    ~FrameDriver();

    FrameContext beginFrame();
    void endFrame();

    void addItem(RenderItem item);
    void addItems(std::span<const RenderItem> items);
    std::span<const GpuPassTiming> gpuPassTimings() const noexcept;

    bool inFrame() const noexcept;
    bool frameBegun() const noexcept;

    void installAsyncSubmitter();
    void addPendingUploadWait(VkSemaphore semaphore, uint64_t token);

    // Called while replacing policies, before the old policy is destroyed.
    void destroyFrameSyncs();
    void releaseCommandPools();

private:
    struct AsyncWait {
        VkSemaphore semaphore = VK_NULL_HANDLE;
        uint64_t    token = 0;
    };

    bool recreateSwapchainForFrame();
    bool prepareFrameSlot();
    bool acquireFrameImage();
    void readPassTimingsIfReady();
    void createFrameSync();
    void publishFrameState();
    std::span<const RenderItem> cullVisibleItems();
    bool ensureItemTransformCapacity(uint32_t count);
    void prepareItemTransforms(std::span<const RenderItem> visible_items);
    void recordFrame(std::span<const RenderItem> visible_items);
    void submitFrame();
    void finalizeFrame();
    void readPassTimings(uint32_t frame_slot);

    Renderer::Impl& host_;

    std::unique_ptr<VulkanCommandBuffer> active_command_buffer;
    VkCommandBuffer                      frame_command_buffer = VK_NULL_HANDLE;

    std::array<bool, VulkanContext::kMaxFramesInFlight> pass_timing_valid{};
    std::array<std::vector<std::string>, VulkanContext::kMaxFramesInFlight>
        pass_timing_names;
    std::vector<GpuPassTiming> pass_timings;

    std::vector<RenderItem>  items;
    std::vector<uint32_t>    cull_indices;
    std::vector<RenderItem>  culled_items;
    std::vector<VkSemaphore> extra_waits_scratch;
    std::vector<uint64_t>    pass_timing_values;

    BufferAllocation        item_transform_allocation;
    std::unique_ptr<Buffer> item_transform_token;
    uint32_t                item_transform_capacity = 0;

    FrameContextState frame_state;
    FrameParams       frame_params;

    std::array<FrameSync, VulkanContext::kMaxFramesInFlight> frame_syncs{};
    std::array<bool, VulkanContext::kMaxFramesInFlight> frame_sync_valid{};
    std::array<CommandPoolToken, VulkanContext::kMaxFramesInFlight>
        command_pool_tokens{};
    std::array<bool, VulkanContext::kMaxFramesInFlight> command_pool_valid{};

    std::array<std::vector<AsyncWait>, VulkanContext::kMaxFramesInFlight>
        async_waits;
    std::vector<AsyncWait> pending_upload_waits;

    std::chrono::steady_clock::time_point last_frame_time{};
    bool                                  has_last_frame_time = false;
    uint32_t                              frame_index = 0;
    uint64_t                              retire_value = 0;
    uint64_t                              frame_timeline_value = 0;
    uint64_t                              completed_retire_value = 0;
    std::array<uint64_t, VulkanContext::kMaxFramesInFlight>
        frame_retire_values{};
    uint32_t slot = 0;
    uint32_t image_index = 0;
    bool     in_frame = false;
    bool     frame_begun = false;
    bool     frame_failed = false;
    bool     window_shown = false;
};

}  // namespace loom::detail
