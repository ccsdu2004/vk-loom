#pragma once

#include <loom/Export.h>

#include <loom/FrameContext.h>
#include <loom/RenderItem.h>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace loom {

// Optional GPU culling output. When `valid` is true, the submit policy may
// consume `indirect_commands` instead of recording CPU draws.
struct LOOM_API GpuCullResult {
    BufferHandle indirect_commands;
    uint32_t     indirect_stride = 0;
    bool         valid = false;
};

class LOOM_API CullPolicy {
public:
    virtual ~CullPolicy() = default;

    virtual const char* name() const noexcept = 0;

    // Appends submitted input indices to `visible_indices` (cleared first).
    // CPU policies append only visible items. GPU cull policies append every
    // input index because visibility is encoded in indirect commands instead.
    // Must not modify `items`.
    virtual void cull(std::span<const RenderItem> items,
                      const FrameContext& frame, const FrameParams& params,
                      std::vector<uint32_t>& visible_indices) = 0;

    // Backends that produce indirect commands expose them here. CPU policies
    // keep the default false result.
    virtual bool gpuResult(GpuCullResult& result) const noexcept {
        (void)result;
        return false;
    }

    // True when the policy needs the GPU-driven culling backend.
    virtual bool requiresGpuBackend() const noexcept { return false; }
};

LOOM_API std::unique_ptr<CullPolicy> createNoneCullPolicy();
LOOM_API std::unique_ptr<CullPolicy> createFrustumCullPolicy();

// Uses a compute dispatch to write per-item indirect commands when a compute
// backend is available; otherwise falls back to CPU frustum culling.
LOOM_API std::unique_ptr<CullPolicy> createGpuCullPolicy();

}  // namespace loom
