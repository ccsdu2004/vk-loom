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
#include <loom/internal/FrameDriver.h>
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
Renderer::Renderer(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Renderer::~Renderer() = default;

Renderer::Renderer(Renderer&&) noexcept = default;

Renderer& Renderer::operator=(Renderer&&) noexcept = default;

Expected<Renderer, Error> Renderer::create(Window& window, Profile profile) {
    if (window.nativeHandle() == nullptr || window.width() == 0 ||
        window.height() == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: window has no native surface"};
    }

    auto validation = Impl::validateProfile(profile);
    if (!validation) {
        return validation.error();
    }

    const bool force_legacy = !profile.backend->supportsDynamicRendering();

    auto context = detail::VulkanContext::create(
        window.nativeHandle(), window.width(), window.height(),
        profile.present.get(), force_legacy);
    if (!context) {
        return context.error();
    }

    auto impl = std::make_unique<Impl>(&window, std::move(profile));
    impl->context = std::shared_ptr<detail::VulkanContext>(
        std::move(*context));
    impl->capabilities = Impl::makeCapabilities(*impl->context);
    if (impl->context->supportsGpuTimestamps()) {
        impl->timestamp_period_ns = impl->context->timestampPeriod();
        VkQueryPoolCreateInfo query_info{};
        query_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        query_info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        query_info.queryCount =
            detail::VulkanContext::kMaxFramesInFlight *
            Impl::kMaxTimedPasses * 2;
        if (vkCreateQueryPool(impl->context->device(), &query_info, nullptr,
                              &impl->pass_timestamp_pool) != VK_SUCCESS) {
            impl->pass_timestamp_pool = VK_NULL_HANDLE;
        }
    }
#if defined(LOOM_VMA_FOUND)
    if (auto* allocator_binding =
            detail::asVulkanAllocatorBinding(*impl->profile.allocator)) {
        allocator_binding->attachVma(impl->context->device(),
                                     impl->context->vmaAllocator());
    }
#endif
    impl->context->setAllocatorPolicy(impl->profile.allocator.get());

    const VkExtent2D extent = impl->context->extent();
    const float aspect =
        extent.height > 0
            ? static_cast<float>(extent.width) / static_cast<float>(extent.height)
            : 1.0f;
    impl->default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    impl->default_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));

    if (auto* sync = detail::asVulkanSyncPolicy(*impl->profile.sync)) {
        if (!sync->initialize(impl->context->device(),
                              detail::VulkanContext::kMaxFramesInFlight)) {
            std::fprintf(stderr,
                         "loom: Renderer::create: failed to initialize the "
                         "Vulkan sync policy; using CPU timing\n");
        }
    }
    if (auto* command_pool =
            detail::asVulkanCommandPoolPolicy(*impl->profile.command_pool)) {
        if (!command_pool->initialize(impl->context->device(),
                                      impl->context->graphicsQueueFamily())) {
            std::fprintf(stderr,
                         "loom: Renderer::create: failed to initialize the "
                         "Vulkan command pool policy\n");
        }
    }
    impl->backend =
        std::make_unique<detail::VulkanGraphBackend>(*impl->context);
    impl->pipeline_cache =
        std::make_shared<detail::VulkanPipelineCache>(*impl->context);
    impl->initServices();
    if (detail::asGpuCullBackendBinding(*impl->profile.cull) != nullptr) {
        if (impl->context->supportsCompute()) {
            impl->gpu_driven =
                std::make_shared<detail::VulkanGpuDrivenBackend>(
                    *impl->context, *impl->pipeline_cache);
        } else {
            std::fprintf(stderr,
                         "loom: Renderer::create: no compute-capable queue; "
                         "GpuCullPolicy falls back to CPU frustum culling\n");
        }
    }
    if (auto* gpu_cull =
            detail::asGpuCullBackendBinding(*impl->profile.cull)) {
        gpu_cull->setGpuDrivenBackend(impl->gpu_driven);
    }
    impl->backend->onSwapchainRecreated();
    impl->graph = detail::ResourceFactory::makeRenderGraph(
        *impl->profile.submit, impl->backend.get());
    impl->graph.setSubmitCapabilities(impl->context->supportsMultiDrawIndirect(),
                                      impl->context
                                          ->supportsDrawIndirectFirstInstance());
    impl->frame = std::make_unique<detail::FrameDriver>(*impl);
    impl->frame->installAsyncSubmitter();
    Impl::addDefaultForwardPass(impl->graph);
    if (!impl->graph.compile()) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: failed to compile the default forward "
                     "pass"};
    }

    return Renderer(std::move(impl));
}

Expected<Renderer, Error> Renderer::createHeadless(uint32_t width,
                                                    uint32_t height,
                                                    Profile profile) {
    if (width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createHeadless: invalid extent"};
    }

    auto validation = Impl::validateProfile(profile);
    if (!validation) {
        return validation.error();
    }

    const bool force_legacy = !profile.backend->supportsDynamicRendering();
    auto context = detail::VulkanContext::createHeadless(
        width, height, profile.present.get(), force_legacy);
    if (!context) {
        return context.error();
    }

    auto impl = std::make_unique<Impl>(nullptr, std::move(profile));
    impl->context =
        std::shared_ptr<detail::VulkanContext>(std::move(*context));
    impl->capabilities = Impl::makeCapabilities(*impl->context);
    if (impl->context->supportsGpuTimestamps()) {
        impl->timestamp_period_ns = impl->context->timestampPeriod();
        VkQueryPoolCreateInfo query_info{};
        query_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        query_info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        query_info.queryCount =
            detail::VulkanContext::kMaxFramesInFlight *
            Impl::kMaxTimedPasses * 2;
        if (vkCreateQueryPool(impl->context->device(), &query_info, nullptr,
                              &impl->pass_timestamp_pool) != VK_SUCCESS) {
            impl->pass_timestamp_pool = VK_NULL_HANDLE;
        }
    }
#if defined(LOOM_VMA_FOUND)
    if (auto* allocator_binding =
            detail::asVulkanAllocatorBinding(*impl->profile.allocator)) {
        allocator_binding->attachVma(impl->context->device(),
                                     impl->context->vmaAllocator());
    }
#endif
    impl->context->setAllocatorPolicy(impl->profile.allocator.get());

    const VkExtent2D extent = impl->context->extent();
    const float aspect =
        extent.height > 0
            ? static_cast<float>(extent.width) /
                  static_cast<float>(extent.height)
            : 1.0f;
    impl->default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    impl->default_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));

    if (auto* sync = detail::asVulkanSyncPolicy(*impl->profile.sync)) {
        if (!sync->initialize(impl->context->device(),
                              detail::VulkanContext::kMaxFramesInFlight)) {
            std::fprintf(stderr,
                         "loom: Renderer::createHeadless: failed to "
                         "initialize the Vulkan sync policy; using CPU "
                         "timing\n");
        }
    }
    if (auto* command_pool =
            detail::asVulkanCommandPoolPolicy(*impl->profile.command_pool)) {
        if (!command_pool->initialize(impl->context->device(),
                                      impl->context->graphicsQueueFamily())) {
            std::fprintf(stderr,
                         "loom: Renderer::createHeadless: failed to "
                         "initialize the Vulkan command pool policy\n");
        }
    }
    impl->backend =
        std::make_unique<detail::VulkanGraphBackend>(*impl->context);
    impl->pipeline_cache =
        std::make_shared<detail::VulkanPipelineCache>(*impl->context);
    impl->initServices();
    if (detail::asGpuCullBackendBinding(*impl->profile.cull) != nullptr) {
        if (impl->context->supportsCompute()) {
            impl->gpu_driven =
                std::make_shared<detail::VulkanGpuDrivenBackend>(
                    *impl->context, *impl->pipeline_cache);
        } else {
            std::fprintf(stderr,
                         "loom: Renderer::createHeadless: no compute-capable "
                         "queue; GpuCullPolicy falls back to CPU frustum "
                         "culling\n");
        }
    }
    if (auto* gpu_cull =
            detail::asGpuCullBackendBinding(*impl->profile.cull)) {
        gpu_cull->setGpuDrivenBackend(impl->gpu_driven);
    }
    impl->backend->onSwapchainRecreated();
    impl->graph = detail::ResourceFactory::makeRenderGraph(
        *impl->profile.submit, impl->backend.get());
    impl->graph.setSubmitCapabilities(
        impl->context->supportsMultiDrawIndirect(),
        impl->context->supportsDrawIndirectFirstInstance());
    impl->graph.setRequireSwapchain(false);
    impl->frame = std::make_unique<detail::FrameDriver>(*impl);
    impl->frame->installAsyncSubmitter();

    return Renderer(std::move(impl));
}

}  // namespace loom
