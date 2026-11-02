#pragma once

#include <loom/FrameContext.h>
#include <loom/RenderItem.h>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace loom {

class CullPolicy {
public:
    virtual ~CullPolicy() = default;

    virtual const char* name() const noexcept = 0;

    // Appends visible input indices to `visible_indices` (cleared first).
    // Must not modify `items`.
    virtual void cull(std::span<const RenderItem> items,
                      const FrameContext& frame, const FrameParams& params,
                      std::vector<uint32_t>& visible_indices) = 0;
};

std::unique_ptr<CullPolicy> createNoneCullPolicy();
std::unique_ptr<CullPolicy> createFrustumCullPolicy();

// Placeholder until compute-driven culling lands; currently uses CPU frustum
// culling so LargeScene can still be constructed.
std::unique_ptr<CullPolicy> createGpuCullPolicy();

}  // namespace loom
