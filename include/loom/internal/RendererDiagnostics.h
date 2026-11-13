#pragma once

#include <cstddef>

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

}  // namespace loom::detail

