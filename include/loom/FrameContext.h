#pragma once

#include <loom/Predef.h>

#include <cstdint>
#include <glm/glm.hpp>

namespace loom {

struct FrameParams {
    glm::mat4 view_matrix;
    glm::mat4 projection_matrix;
    glm::vec3 camera_position;
    float     time_seconds;
};

namespace detail {
struct FrameContextState;
}

class FrameContext {
public:
    FrameContext() noexcept = default;

    uint64_t timelineValue() const noexcept;
    uint32_t swapchainImageIndex() const noexcept;
    uint32_t frameIndex() const noexcept;
    float    elapsedTime() const noexcept;

    CommandBuffer& commandBuffer() noexcept;
    DeletionQueue& deletionQueue() noexcept;

private:
    friend class Renderer;

    explicit FrameContext(detail::FrameContextState* state) noexcept;

    detail::FrameContextState* state_ = nullptr;
};

}  // namespace loom
