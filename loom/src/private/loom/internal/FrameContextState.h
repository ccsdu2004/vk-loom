#pragma once

#include <loom/FrameContext.h>
#include <loom/Predef.h>

#include <cstdint>
#include <vector>

namespace loom::detail {

struct FrameContextState {
    uint64_t timeline_value = 0;
    uint32_t swapchain_image_index = 0;
    uint32_t frame_index = 0;
    float    elapsed_time = 0.0f;
    const FrameParams* frame_params = nullptr;
    CommandBuffer* command_buffer = nullptr;
    DeletionQueue* deletion_queue = nullptr;
    const std::vector<GpuPassTiming>* gpu_pass_timings = nullptr;
};

}  // namespace loom::detail
