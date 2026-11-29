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

void Renderer::setCamera(Camera* camera) noexcept {
    if (impl_ != nullptr) {
        impl_->camera = camera;
    }
}

float Renderer::gpuFrameTimeSeconds() const noexcept {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return 0.0f;
    }
    return impl_->context->lastGpuFrameTimeSeconds();
}

const DeviceCapabilities& Renderer::capabilities() const noexcept {
    static const DeviceCapabilities empty{};
    return impl_ == nullptr ? empty : impl_->capabilities;
}

std::span<const GpuPassTiming> Renderer::gpuPassTimings() const noexcept {
    if (impl_ == nullptr) {
        return {};
    }
    return impl_->pass_timings;
}

Expected<void, Error> Renderer::loadPipelineCache(
    const std::string& path) {
    if (impl_ == nullptr || impl_->pipeline_cache == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::loadPipelineCache: renderer is empty"};
    }
    return impl_->pipeline_cache->loadFromFile(path);
}

Expected<void, Error> Renderer::savePipelineCache(
    const std::string& path) const {
    if (impl_ == nullptr || impl_->pipeline_cache == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::savePipelineCache: renderer is empty"};
    }
    return impl_->pipeline_cache->saveToFile(path);
}

size_t Renderer::pipelineCount() const {
    if (impl_ == nullptr || impl_->pipeline_cache == nullptr) {
        return 0;
    }
    return impl_->pipeline_cache->pipelineCount();
}

size_t Renderer::pipelineCacheSize() const {
    if (impl_ == nullptr || impl_->pipeline_cache == nullptr) {
        return 0;
    }
    return impl_->pipeline_cache->cacheSize();
}

void Renderer::draw(MeshHandle mesh, MaterialHandle material) {
    draw(mesh, material, glm::mat4(1.0f));
}

void Renderer::draw(MeshHandle mesh, MaterialHandle material,
                    const glm::mat4& world_transform) {
    if (impl_ == nullptr) {
        return;
    }

    RenderItem item;
    item.mesh = mesh;
    item.material = material;
    item.world_transform = world_transform;
    if (mesh) {
        item.bounds = transformBounds(mesh.get()->localBounds(), world_transform);
    }
    impl_->items.push_back(item);
}

void Renderer::drawInstanced(MeshHandle mesh, MaterialHandle material,
                             BufferHandle instance_buffer,
                             uint32_t instance_count,
                             const glm::mat4& world_transform) {
    if (impl_ == nullptr) {
        return;
    }

    RenderItem item;
    item.mesh = mesh;
    item.material = material;
    item.world_transform = world_transform;
    item.instance_buffer = instance_buffer;
    item.instance_count = instance_count;
    if (mesh) {
        item.bounds = transformBounds(mesh.get()->localBounds(), world_transform);
    }
    impl_->items.push_back(item);
}

void Renderer::submit(std::span<const RenderItem> items) {
    if (impl_ == nullptr) {
        return;
    }

    for (const RenderItem& incoming : items) {
        RenderItem item = incoming;
        if (!item.bounds.isValid() && item.mesh) {
            item.bounds = transformBounds(item.mesh.get()->localBounds(),
                                          item.world_transform);
        }
        impl_->items.push_back(item);
    }
}

RenderGraph& Renderer::graph() noexcept {
    return impl_->graph;
}

Expected<void, Error> Renderer::setSyncPolicy(
    std::unique_ptr<SyncPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setSyncPolicy: renderer is empty"};
    }

    auto replaced = impl_->replacePolicy(
        "Renderer::setSyncPolicy", impl_->profile.sync, std::move(policy),
        [&] {
            if (impl_->profile.sync) {
                for (size_t index = 0;
                     index < impl_->frame_sync_valid.size(); ++index) {
                    if (!impl_->frame_sync_valid[index]) {
                        continue;
                    }
                    impl_->profile.sync->waitForFrame(
                        impl_->frame_syncs[index]);
                    impl_->profile.sync->destroyFrameSync(
                        impl_->frame_syncs[index]);
                    impl_->frame_sync_valid[index] = false;
                }
            }
            return Expected<void, Error>{};
        });
    if (!replaced) {
        return replaced;
    }

    if (auto* sync = detail::asVulkanSyncPolicy(*impl_->profile.sync)) {
        if (!sync->initialize(impl_->context->device(),
                              detail::VulkanContext::kMaxFramesInFlight)) {
            std::fprintf(stderr,
                         "loom: Renderer::setSyncPolicy: failed to initialize "
                         "the Vulkan sync policy\n");
        }
    }
    return {};
}

Expected<void, Error> Renderer::setSubmitPolicy(
    std::unique_ptr<SubmitPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setSubmitPolicy: renderer is empty"};
    }

    auto replaced = impl_->replacePolicy(
        "Renderer::setSubmitPolicy", impl_->profile.submit,
        std::move(policy));
    if (!replaced) {
        return replaced;
    }
    detail::ResourceFactory::rebindSubmitPolicy(impl_->graph,
                                                *impl_->profile.submit);
    return {};
}

Expected<void, Error> Renderer::setBackendPolicy(
    std::unique_ptr<BackendPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setBackendPolicy: renderer is empty"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setBackendPolicy: policy is null"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setBackendPolicy: cannot change policies while "
                     "a frame is in flight"};
    }
    if (impl_->context != nullptr &&
        policy->supportsDynamicRendering() !=
            impl_->context->supportsDynamicRendering()) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setBackendPolicy: the dynamic/legacy render "
                     "path cannot change after device creation"};
    }
    return impl_->replacePolicy("Renderer::setBackendPolicy",
                                impl_->profile.backend, std::move(policy));
}

Expected<void, Error> Renderer::setAllocatorPolicy(
    std::unique_ptr<AllocatorPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setAllocatorPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setAllocatorPolicy: cannot change policies "
                     "while a frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setAllocatorPolicy: policy is null"};
    }

    std::unique_ptr<AllocatorPolicy> previous =
        std::move(impl_->profile.allocator);
    impl_->profile.allocator = std::move(policy);
    auto validation = Impl::validateProfile(impl_->profile);
    if (!validation) {
        impl_->profile.allocator = std::move(previous);
        return validation.error();
    }

#if defined(LOOM_VMA_FOUND)
    if (auto* allocator_binding =
            detail::asVulkanAllocatorBinding(*impl_->profile.allocator)) {
        allocator_binding->attachVma(impl_->context->device(),
                                     impl_->context->vmaAllocator());
    }
#endif
    impl_->context->setAllocatorPolicy(impl_->profile.allocator.get());
    impl_->context->retireAllocatorPolicy(std::move(previous));
    return {};
}

Expected<void, Error> Renderer::setCullPolicy(
    std::unique_ptr<CullPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setCullPolicy: renderer is empty"};
    }

    auto replaced = impl_->replacePolicy(
        "Renderer::setCullPolicy", impl_->profile.cull, std::move(policy));
    if (!replaced) {
        return replaced;
    }
    if (auto* gpu_cull =
            detail::asGpuCullBackendBinding(*impl_->profile.cull)) {
        if (impl_->gpu_driven == nullptr &&
            impl_->context->supportsCompute()) {
            impl_->gpu_driven =
                std::make_shared<detail::VulkanGpuDrivenBackend>(
                    *impl_->context, *impl_->pipeline_cache);
        }
        gpu_cull->setGpuDrivenBackend(impl_->gpu_driven);
    }
    return {};
}

Expected<void, Error> Renderer::setCommandPoolPolicy(
    std::unique_ptr<CommandPoolPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setCommandPoolPolicy: renderer is empty"};
    }

    auto replaced = impl_->replacePolicy(
        "Renderer::setCommandPoolPolicy", impl_->profile.command_pool,
        std::move(policy), [&] {
            (void)impl_->context->waitIdle();
            for (size_t index = 0; index < impl_->command_pool_valid.size();
                 ++index) {
                if (impl_->command_pool_valid[index]) {
                    impl_->profile.command_pool->release(
                        impl_->command_pool_tokens[index]);
                    impl_->command_pool_valid[index] = false;
                }
            }
            return Expected<void, Error>{};
        });
    if (!replaced) {
        return replaced;
    }

    if (auto* command_pool = detail::asVulkanCommandPoolPolicy(
            *impl_->profile.command_pool)) {
        if (!command_pool->initialize(impl_->context->device(),
                                      impl_->context->graphicsQueueFamily())) {
            std::fprintf(stderr,
                         "loom: Renderer::setCommandPoolPolicy: failed to "
                         "initialize the Vulkan command pool policy\n");
        }
    }
    return {};
}

Expected<void, Error> Renderer::setPresentPolicy(
    std::unique_ptr<PresentPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setPresentPolicy: renderer is empty"};
    }

    auto replaced = impl_->replacePolicy(
        "Renderer::setPresentPolicy", impl_->profile.present,
        std::move(policy));
    if (!replaced) {
        return replaced;
    }
    impl_->context->setPresentPolicy(impl_->profile.present.get());
    impl_->context->requestRecreate();
    return {};
}

FrameContext Renderer::beginFrame() {
    if (impl_ == nullptr) {
        return FrameContext(nullptr);
    }

    Impl& self = *impl_;
    if (self.in_frame) {
        std::fprintf(stderr,
                     "loom: Renderer::beginFrame: a frame is already open\n");
        return FrameContext(nullptr);
    }

    if (const uint32_t limit = self.profile.present->frameRateLimit();
        limit > 0) {
        const auto now = std::chrono::steady_clock::now();
        if (self.has_last_frame_time) {
            const auto interval = std::chrono::duration_cast<
                std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(1.0 / static_cast<double>(limit)));
            std::this_thread::sleep_until(self.last_frame_time + interval);
        }
        self.last_frame_time = std::chrono::steady_clock::now();
        self.has_last_frame_time = true;
    }

    if (!self.recreateSwapchainForFrame()) {
        return FrameContext(nullptr);
    }
    self.prepareFrameSlot();
    if (!self.acquireFrameImage()) {
        return FrameContext(nullptr);
    }
    self.readPassTimingsIfReady();
    self.createFrameSync();
    self.publishFrameState();
    return detail::ResourceFactory::makeFrameContext(self.frame_state);
}

void Renderer::endFrame() {
    if (impl_ == nullptr) {
        return;
    }

    Impl& self = *impl_;
    if (!self.in_frame) {
        std::fprintf(stderr,
                     "loom: Renderer::endFrame: no frame is open\n");
        return;
    }

    if (self.frame_begun) {
        auto visible_items = self.cullVisibleItems();
        self.prepareItemTransforms(visible_items);
        self.recordFrame(visible_items);
        // Show the window only once the first frame has been recorded. This
        // keeps the window hidden during device/asset/pipeline initialization
        // and presents directly into a visible surface, avoiding a white flash.
        if (self.window != nullptr && !self.window_shown &&
            !self.frame_failed) {
            self.window->show();
            self.window_shown = true;
        }
        self.submitFrame();
    }
    self.finalizeFrame();
}

}  // namespace loom
