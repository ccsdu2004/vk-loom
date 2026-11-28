#pragma once

#include <loom/Export.h>

#include <cstddef>
#include <cstdint>

namespace loom {
class Renderer;
}

namespace loom::detail {

// Test/diagnostic hook: blocks until the renderer's device is idle.
void rendererWaitIdle(Renderer& renderer);

// Number of live GPU buffers currently owned by the profile's AllocatorPolicy.
std::size_t rendererPolicyAllocationCount(Renderer& renderer);

// True when the profile's AllocatorPolicy allocates Vulkan buffers.
bool rendererGpuAllocatorActive(Renderer& renderer);

// Device capability queries used by contract tests.
bool rendererSupportsDrawIndirectFirstInstance(Renderer& renderer);

// Number of entries in the renderer-level weak GPU resource table.
std::size_t rendererGpuResourceRegistrationCount(Renderer& renderer);

// Number of vkQueuePresentKHR calls made by the renderer.
uint64_t rendererPresentCount(Renderer& renderer);

// Process-wide Vulkan validation warning/error counter.
LOOM_API uint64_t validationIssueCount();
LOOM_API void resetValidationIssueCount();

}  // namespace loom::detail

