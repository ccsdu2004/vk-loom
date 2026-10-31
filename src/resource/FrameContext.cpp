#include <loom/FrameContext.h>

#include <loom/DeletionQueue.h>

#include <cassert>

namespace loom {

namespace detail {

struct FrameContextState {
    uint64_t timeline_value = 0;
    uint32_t swapchain_image_index = 0;
    uint32_t frame_index = 0;
    float    elapsed_time = 0.0f;
    CommandBuffer* command_buffer = nullptr;
    DeletionQueue* deletion_queue = nullptr;
};

}  // namespace detail

FrameContext::FrameContext(detail::FrameContextState* state) noexcept
    : state_(state) {}

uint64_t FrameContext::timelineValue() const noexcept {
    return state_ != nullptr ? state_->timeline_value : 0;
}

uint32_t FrameContext::swapchainImageIndex() const noexcept {
    return state_ != nullptr ? state_->swapchain_image_index : 0;
}

uint32_t FrameContext::frameIndex() const noexcept {
    return state_ != nullptr ? state_->frame_index : 0;
}

float FrameContext::elapsedTime() const noexcept {
    return state_ != nullptr ? state_->elapsed_time : 0.0f;
}

CommandBuffer& FrameContext::commandBuffer() noexcept {
    assert(state_ != nullptr && state_->command_buffer != nullptr);
    return *state_->command_buffer;
}

DeletionQueue& FrameContext::deletionQueue() noexcept {
    assert(state_ != nullptr && state_->deletion_queue != nullptr);
    return *state_->deletion_queue;
}

}  // namespace loom
