#include <loom/FrameContext.h>

#include <loom/DeletionQueue.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>

#include <cassert>

namespace loom {

FrameContext::FrameContext(detail::FrameContextState* state) noexcept
    : state_(state) {}

bool FrameContext::isValid() const noexcept {
    return state_ != nullptr && state_->command_buffer != nullptr &&
           state_->deletion_queue != nullptr;
}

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

const FrameParams& FrameContext::frameParams() const noexcept {
    static const FrameParams fallback{};
    return state_ != nullptr && state_->frame_params != nullptr
               ? *state_->frame_params
               : fallback;
}

std::span<const GpuPassTiming> FrameContext::gpuPassTimings() const noexcept {
    if (state_ == nullptr || state_->gpu_pass_timings == nullptr) {
        return {};
    }
    return *state_->gpu_pass_timings;
}

CommandBuffer& FrameContext::commandBuffer() const noexcept {
    assert(isValid());
    return *state_->command_buffer;
}

DeletionQueue& FrameContext::deletionQueue() const noexcept {
    assert(isValid());
    return *state_->deletion_queue;
}

namespace detail {

FrameContext ResourceFactory::makeFrameContext(FrameContextState& state) {
    return FrameContext(&state);
}

}  // namespace detail

}  // namespace loom
