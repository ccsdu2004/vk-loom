#include <loom/Renderer.h>

#include <loom/BoundingBox.h>
#include <loom/Camera.h>
#include <loom/Window.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>
#include <loom/internal/RendererImpl.h>

#include "device/GpuResourceLifetime.h"
#include "device/RendererResourceService.h"
#include "device/TextureService.h"
#include "device/VulkanCommandBuffer.h"

#include <mutex>
#include "device/VulkanContext.h"
#include "device/VulkanGraphBackend.h"
#include "device/VulkanMaterial.h"
#include "device/VulkanGpuDriven.h"
#include "device/VulkanPipelineCache.h"
#include "policy/CommandPoolPoliciesInternal.h"
#include "policy/GpuDrivenPoliciesInternal.h"
#include "policy/SyncPoliciesInternal.h"

#if defined(LOOM_VMA_FOUND)
#include "policy/AllocatorPoliciesInternal.h"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <thread>
#include <cstdio>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace loom {

namespace detail {

std::shared_ptr<GpuDrivenBackend> rendererGpuDrivenBackend(
    Renderer& renderer) {
    if (renderer.impl_ == nullptr) {
        return nullptr;
    }
    return renderer.impl_->gpu_driven;
}

void rendererWaitIdle(Renderer& renderer) {
    if (renderer.impl_ != nullptr && renderer.impl_->context != nullptr) {
        (void)renderer.impl_->context->waitIdle();
    }
}

std::size_t rendererPolicyAllocationCount(Renderer& renderer) {
    if (renderer.impl_ == nullptr || renderer.impl_->context == nullptr) {
        return 0;
    }
    return renderer.impl_->context->policyAllocationCount();
}

bool rendererGpuAllocatorActive(Renderer& renderer) {
    return renderer.impl_ != nullptr &&
           renderer.impl_->profile.allocator != nullptr &&
           renderer.impl_->profile.allocator->supportsGpuAllocation();
}

bool rendererSupportsDrawIndirectFirstInstance(Renderer& renderer) {
    if (renderer.impl_ == nullptr || renderer.impl_->context == nullptr) {
        return false;
    }
    return renderer.impl_->context->supportsDrawIndirectFirstInstance();
}

std::size_t rendererGpuResourceRegistrationCount(Renderer& renderer) {
    if (renderer.impl_ == nullptr) {
        return 0;
    }
    return renderer.impl_->gpu_resources.size();
}

uint64_t rendererPresentCount(Renderer& renderer) {
    if (renderer.impl_ == nullptr || renderer.impl_->context == nullptr) {
        return 0;
    }
    return renderer.impl_->context->presentCount();
}

}  // namespace detail

}  // namespace loom
