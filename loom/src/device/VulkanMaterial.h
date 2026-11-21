#pragma once

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/internal/ResourceFactory.h>

#include <memory>
#include <mutex>

namespace loom::detail {

// Serializes material state reads (binding/sampler snapshots) with mutations
// such as Renderer::updateMaterialSamplers.
std::mutex& materialBindMutex();

// Ring of uniform slices so every bind sees a stable copy while previous
// draws/frames or parallel command buffer recordings may still be in flight.
inline constexpr uint32_t kUniformBufferSlices = 1024;

class VulkanContext;

Expected<MaterialGpuData, Error> createVulkanMaterial(
    VulkanContext& context, const MaterialDesc& desc,
    std::weak_ptr<VulkanContext> lifetime);

// Creates a standalone VkSampler (returned as void*) for runtime sampler
// updates. Returns nullptr on failure.
void* createVulkanSampler(VulkanContext& context, const SamplerDesc& desc);

}  // namespace loom::detail
