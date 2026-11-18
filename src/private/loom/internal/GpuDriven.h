#pragma once

#include <loom/CommandBuffer.h>
#include <loom/FrameContext.h>
#include <loom/RenderItem.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <memory>
#include <span>

namespace loom {
class Renderer;
}

namespace loom::detail {

// Per-frame GPU culling output. `indirect_commands` holds one
// VkDrawIndexedIndirectCommand per input item, in the same order as the
// RenderItem list handed to GpuDrivenBackend::recordCull(). Culled items are
// encoded with indexCount == 0.
struct GpuDrivenFrame {
    BufferHandle visible_indices;
    BufferHandle indirect_commands;
    uint32_t     command_capacity = 0;
    uint32_t     indirect_stride = 0;
    bool         valid = false;
};

// Result of GpuDrivenBackend::readbackCull(). `commands` and
// `visible_indices` alias mapped backend memory and stay valid until the next
// recordCull() for the same frame slot.
struct GpuDrivenReadback {
    std::span<const uint32_t> commands;
    std::span<const uint32_t> visible_indices;
    uint32_t                  visible_count = 0;
    uint32_t                  item_count = 0;
    uint32_t                  indirect_stride = 0;
};

class GpuDrivenBackend {
public:
    virtual ~GpuDrivenBackend() = default;

    virtual bool ready() const noexcept = 0;

    virtual const GpuDrivenFrame& recordCull(
        CommandBuffer& command_buffer, std::span<const RenderItem> items,
        const FrameParams& params, const FrameContext& frame) = 0;

    // Diagnostic/test hook: waits for the device and copies the most recent
    // culling output into `result`. Returns false when no valid cull exists or
    // the backend is not ready.
    virtual bool readbackCull(GpuDrivenReadback& result) = 0;
};

// Test/diagnostic hook returning the GPU-driven backend owned by `renderer`.
// Returns nullptr when the renderer has no GPU culling backend.
std::shared_ptr<GpuDrivenBackend> rendererGpuDrivenBackend(
    Renderer& renderer);

}  // namespace loom::detail
