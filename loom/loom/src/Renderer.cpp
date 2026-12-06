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
#include "policy/PolicyServiceHost.h"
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
#include <cstdlib>
#include <thread>
#include <cstdio>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace loom {
Renderer::Renderer(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Renderer::~Renderer() {
    if (impl_ != nullptr && impl_->pipeline_cache != nullptr &&
        !impl_->pipeline_cache_path.empty()) {
        (void)impl_->pipeline_cache->saveToFile(impl_->pipeline_cache_path);
    }
}

Renderer::Renderer(Renderer&&) noexcept = default;

Renderer& Renderer::operator=(Renderer&&) noexcept = default;

Expected<Renderer, Error> Renderer::create(Window& window, Profile profile) {
    const auto t_start = std::chrono::steady_clock::now();
    if (window.nativeHandle() == nullptr || window.width() == 0 ||
        window.height() == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: window has no native surface"};
    }

    auto validation = Impl::validateProfile(profile);
    if (!validation) {
        return validation.error();
    }
    const auto t_validate = std::chrono::steady_clock::now();

    const bool force_legacy = !profile.backend->supportsDynamicRendering();

    auto context = detail::VulkanContext::create(
        window.nativeHandle(), window.width(), window.height(),
        profile.present.get(), force_legacy);
    if (!context) {
        return context.error();
    }
    const auto t_context = std::chrono::steady_clock::now();

    auto impl = std::make_unique<Impl>(&window, std::move(profile));
    impl->startup_timing = std::getenv("LOOM_STARTUP_TIMING") != nullptr;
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
    const VkExtent2D extent = impl->context->extent();
    const float aspect =
        extent.height > 0
            ? static_cast<float>(extent.width) / static_cast<float>(extent.height)
            : 1.0f;
    impl->default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    impl->default_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));

    impl->backend =
        std::make_unique<detail::VulkanGraphBackend>(*impl->context);
    impl->pipeline_cache =
        std::make_shared<detail::VulkanPipelineCache>(*impl->context);
    if (const char* cache_path = std::getenv("LOOM_PIPELINE_CACHE");
        cache_path != nullptr && *cache_path != '\0') {
        impl->pipeline_cache_path = cache_path;
        (void)impl->pipeline_cache->loadFromFile(impl->pipeline_cache_path);
    }
    impl->initServices();
    impl->policy_services.context = impl->context.get();
    impl->policy_services.pipeline_cache = impl->pipeline_cache.get();
    impl->policy_services.gpu_driven = &impl->gpu_driven;
    detail::attachPolicyServices(impl->profile, impl->policy_services);
    impl->context->setAllocatorPolicy(impl->profile.allocator.get());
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

    if (impl->startup_timing) {
        const auto t_end = std::chrono::steady_clock::now();
        const auto ms = [](auto a, auto b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        std::fprintf(stderr,
                     "loom startup: validate=%.2fms context=%.2fms "
                     "services+graph=%.2fms total=%.2fms\n",
                     ms(t_start, t_validate), ms(t_validate, t_context),
                     ms(t_context, t_end), ms(t_start, t_end));
    }

    return Renderer(std::move(impl));
}

Expected<Renderer, Error> Renderer::createHeadless(uint32_t width,
                                                    uint32_t height,
                                                    Profile profile) {
    const auto t_start = std::chrono::steady_clock::now();
    if (width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createHeadless: invalid extent"};
    }

    auto validation = Impl::validateProfile(profile);
    if (!validation) {
        return validation.error();
    }
    const auto t_validate = std::chrono::steady_clock::now();

    const bool force_legacy = !profile.backend->supportsDynamicRendering();
    auto context = detail::VulkanContext::createHeadless(
        width, height, profile.present.get(), force_legacy);
    if (!context) {
        return context.error();
    }
    const auto t_context = std::chrono::steady_clock::now();

    auto impl = std::make_unique<Impl>(nullptr, std::move(profile));
    impl->startup_timing = std::getenv("LOOM_STARTUP_TIMING") != nullptr;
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
    const VkExtent2D extent = impl->context->extent();
    const float aspect =
        extent.height > 0
            ? static_cast<float>(extent.width) /
                  static_cast<float>(extent.height)
            : 1.0f;
    impl->default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    impl->default_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));

    impl->backend =
        std::make_unique<detail::VulkanGraphBackend>(*impl->context);
    impl->pipeline_cache =
        std::make_shared<detail::VulkanPipelineCache>(*impl->context);
    if (const char* cache_path = std::getenv("LOOM_PIPELINE_CACHE");
        cache_path != nullptr && *cache_path != '\0') {
        impl->pipeline_cache_path = cache_path;
        (void)impl->pipeline_cache->loadFromFile(impl->pipeline_cache_path);
    }
    impl->initServices();
    impl->policy_services.context = impl->context.get();
    impl->policy_services.pipeline_cache = impl->pipeline_cache.get();
    impl->policy_services.gpu_driven = &impl->gpu_driven;
    detail::attachPolicyServices(impl->profile, impl->policy_services);
    impl->context->setAllocatorPolicy(impl->profile.allocator.get());
    impl->backend->onSwapchainRecreated();
    impl->graph = detail::ResourceFactory::makeRenderGraph(
        *impl->profile.submit, impl->backend.get());
    impl->graph.setSubmitCapabilities(
        impl->context->supportsMultiDrawIndirect(),
        impl->context->supportsDrawIndirectFirstInstance());
    impl->graph.setRequireSwapchain(false);
    impl->frame = std::make_unique<detail::FrameDriver>(*impl);
    impl->frame->installAsyncSubmitter();

    if (impl->startup_timing) {
        const auto t_end = std::chrono::steady_clock::now();
        const auto ms = [](auto a, auto b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        std::fprintf(stderr,
                     "loom startup: validate=%.2fms context=%.2fms "
                     "services+graph=%.2fms total=%.2fms\n",
                     ms(t_start, t_validate), ms(t_validate, t_context),
                     ms(t_context, t_end), ms(t_start, t_end));
    }

    return Renderer(std::move(impl));
}

}  // namespace loom
