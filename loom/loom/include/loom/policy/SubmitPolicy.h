#pragma once

#include <loom/Export.h>

#include <loom/CommandBuffer.h>
#include <loom/FrameContext.h>
#include <loom/RenderItem.h>

#include <cstdint>
#include <memory>
#include <span>

namespace loom {

struct LOOM_API SubmitContext {
    CommandBuffer&              command_buffer;
    const FrameParams&          frame_params;
    const FrameContext&         frame;
    std::span<const RenderItem> items;
    MaterialHandle              override_material;

    // Populated when GpuCullPolicy produced indirect commands. One command is
    // stored per input item, in input order.
    BufferHandle indirect_commands;
    uint32_t     indirect_stride = 0;
    bool         gpu_culled = false;

    // Per-item world transforms for materials that declare
    // MaterialDesc::item_transform_buffer_binding. Ordered like `items`.
    BufferHandle item_transforms;

    // Device capabilities for the GPU-driven paths.
    bool supports_multi_draw_indirect = true;
    bool supports_draw_indirect_first_instance = true;
};

class LOOM_API SubmitPolicy {
public:
    virtual ~SubmitPolicy() = default;

    virtual void submit(const SubmitContext& context) = 0;
    virtual const char* name() const noexcept = 0;

    // True when the policy consumes GPU-driven indirect commands.
    virtual bool requiresGpuDriven() const noexcept { return false; }
};

// Sorts by pipeline then sort_key. The binding receives world_transform.
LOOM_API std::unique_ptr<SubmitPolicy> createCpuSortedSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

// Draws in input order without sorting.
LOOM_API std::unique_ptr<SubmitPolicy> createImmediateSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

// Consumes GPU-written indirect commands when GpuCullPolicy produced them;
// otherwise falls back to the CPU sorted path.
LOOM_API std::unique_ptr<SubmitPolicy> createGpuDrivenSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

}  // namespace loom
