#pragma once

#include <loom/FrameContext.h>
#include <loom/RenderItem.h>

#include <span>
#include <vector>

namespace loom {

class CullPolicy {
public:
    virtual ~CullPolicy() = default;

    virtual const char* name() const noexcept = 0;

    // Returns the visible subset in input order. Must not modify `items`.
    virtual std::vector<RenderItem> cull(std::span<const RenderItem> items,
                                         const FrameContext& frame,
                                         const FrameParams& params) = 0;
};

class NoneCullPolicy final : public CullPolicy {
public:
    const char* name() const noexcept override;

    std::vector<RenderItem> cull(std::span<const RenderItem> items,
                                 const FrameContext& frame,
                                 const FrameParams& params) override;
};

class FrustumCullPolicy final : public CullPolicy {
public:
    const char* name() const noexcept override;

    std::vector<RenderItem> cull(std::span<const RenderItem> items,
                                 const FrameContext& frame,
                                 const FrameParams& params) override;
};

}  // namespace loom
