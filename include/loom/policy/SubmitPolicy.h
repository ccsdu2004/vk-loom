#pragma once

#include <loom/CommandBuffer.h>
#include <loom/FrameContext.h>
#include <loom/RenderItem.h>

#include <cstdint>
#include <memory>
#include <span>

namespace loom {

struct SubmitContext {
    CommandBuffer&              command_buffer;
    const FrameParams&          frame_params;
    const FrameContext&         frame;
    std::span<const RenderItem> items;
    MaterialHandle              override_material;
};

class SubmitPolicy {
public:
    virtual ~SubmitPolicy() = default;

    virtual void submit(const SubmitContext& context) = 0;
    virtual const char* name() const noexcept = 0;
};

// Sorts by pipeline then sort_key. The binding receives world_transform.
std::unique_ptr<SubmitPolicy> createCpuSortedSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

// Draws in input order without sorting.
std::unique_ptr<SubmitPolicy> createImmediateSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

// Placeholder until compute-driven recording lands; currently uses the CPU
// sorted path so LargeScene can still be constructed.
std::unique_ptr<SubmitPolicy> createGpuDrivenSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

}  // namespace loom
