#pragma once

#include <loom/Export.h>

#include <loom/Predef.h>

#include <cstdint>
#include <span>
#include <string>
#include <glm/glm.hpp>

namespace loom {

struct LOOM_API GpuPassTiming {
    std::string name;
    float       seconds = 0.0f;
};

struct LOOM_API FrameParams {
    glm::mat4 view_matrix{1.0f};
    glm::mat4 projection_matrix{1.0f};
    glm::vec3 camera_position{0.0f};
    float     time_seconds = 0.0f;
};

namespace detail {
struct FrameContextState;
class ResourceFactory;
class FrameDriver;
}

// Frame-local view. Valid only between Renderer::beginFrame() and
// Renderer::endFrame(); do not retain it across frames.
class LOOM_API FrameContext {
public:
    // False when Renderer::beginFrame() failed (for example an out-of-date
    // swapchain or minimized window) or after Renderer::endFrame().
    bool isValid() const noexcept;
    explicit operator bool() const noexcept { return isValid(); }

    uint64_t timelineValue() const noexcept;
    uint32_t swapchainImageIndex() const noexcept;
    uint32_t frameIndex() const noexcept;
    float    elapsedTime() const noexcept;

    // Frame parameters (view/projection/camera/time) for this frame.
    const FrameParams& frameParams() const noexcept;

    // Per-pass GPU timings from the most recently completed frame using this
    // frame's slot. Empty when timestamps are unsupported.
    std::span<const GpuPassTiming> gpuPassTimings() const noexcept;

    CommandBuffer& commandBuffer() const noexcept;
    DeletionQueue& deletionQueue() const noexcept;

private:
    friend class Renderer;
    friend class detail::ResourceFactory;
    friend class detail::FrameDriver;

    explicit FrameContext(detail::FrameContextState* state) noexcept;

    detail::FrameContextState* state_ = nullptr;
};

}  // namespace loom
