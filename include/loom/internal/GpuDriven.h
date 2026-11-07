#pragma once

#include <loom/CommandBuffer.h>
#include <loom/FrameContext.h>
#include <loom/RenderItem.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <span>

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

class GpuDrivenBackend {
public:
    virtual ~GpuDrivenBackend() = default;

    virtual bool ready() const noexcept = 0;

    virtual const GpuDrivenFrame& recordCull(
        CommandBuffer& command_buffer, std::span<const RenderItem> items,
        const FrameParams& params, const FrameContext& frame) = 0;
};

}  // namespace loom::detail
