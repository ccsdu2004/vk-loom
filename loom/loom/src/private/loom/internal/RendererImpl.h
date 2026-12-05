#include <loom/Renderer.h>

#include <loom/BoundingBox.h>
#include <loom/Camera.h>
#include <loom/Window.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/GpuDriven.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>

#include "device/GpuResourceLifetime.h"
#include "device/RendererResourceService.h"
#include "device/TextureService.h"
#include "device/VulkanCommandBuffer.h"

#include <mutex>
#include "device/VulkanContext.h"
#include "device/VulkanGraphBackend.h"
#include "device/VulkanMaterial.h"
#include "device/VulkanPipelineCache.h"
#include "policy/CommandPoolPoliciesInternal.h"
#include "policy/PolicyServiceHost.h"
#include "policy/GpuDrivenPoliciesInternal.h"
#include "policy/SyncPoliciesInternal.h"

#if defined(LOOM_VMA_FOUND)
#include "policy/AllocatorPoliciesInternal.h"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <thread>
#include <cstdio>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace loom {

struct Renderer::Impl {
    static constexpr uint32_t kMaxTimedPasses = 32;

    static Expected<void, Error> validateProfile(const Profile& profile) {
        if (!profile.sync || !profile.lifetime || !profile.submit ||
            !profile.backend || !profile.allocator || !profile.cull ||
            !profile.command_pool || !profile.present) {
            return Error{Error::Code::InvalidPolicyCombination,
                         "Renderer::create: every Profile slot must be "
                         "populated"};
        }

        const bool external_sync = profile.sync->supportsExternalInjection();
        const bool auto_lifetime = profile.lifetime->isAutomatic();
        if (external_sync && auto_lifetime) {
            return Error{Error::Code::InvalidPolicyCombination,
                         "ExternalSyncPolicy cannot be combined with "
                         "AutoLifetimePolicy"};
        }

        const bool gpu_driven = profile.submit->requiresGpuDriven();
        const bool gpu_cull = profile.cull->requiresGpuBackend();
        if ((gpu_driven || gpu_cull) &&
            !profile.backend->supportsComputePasses()) {
            return Error{Error::Code::InvalidPolicyCombination,
                         "GPU-driven submission and culling require a "
                         "backend with compute pass support"};
        }

        return {};
    }

    static void addDefaultForwardPass(RenderGraph& graph) {
        graph.addPass("forward", [](PassBuilder& builder) {
            const TextureHandle depth =
                builder.createDepth("depth", DepthDesc{});
            builder.write(ResourceHandle{depth});
            builder.writeSwapchain();
            builder.submitItems();
        });
    }

    static DeviceCapabilities makeCapabilities(
        const detail::VulkanContext& context) {
        DeviceCapabilities capabilities;
        capabilities.dynamic_rendering = context.supportsDynamicRendering();
        capabilities.timeline_semaphore = context.supportsTimelineSemaphore();
        capabilities.compute = context.supportsCompute();
        capabilities.geometry_shader = context.supportsGeometryShader();
        capabilities.tessellation_shader =
            context.supportsTessellationShader();
        capabilities.multi_draw_indirect = context.supportsMultiDrawIndirect();
        capabilities.draw_indirect_first_instance =
            context.supportsDrawIndirectFirstInstance();
        capabilities.shader_draw_parameters =
            context.supportsShaderDrawParameters();
        capabilities.fill_mode_non_solid =
            context.supportsFillModeNonSolid();
        capabilities.multi_viewport = context.supportsMultiViewport();
        capabilities.wide_lines = context.supportsWideLines();
        capabilities.pipeline_statistics_query =
            context.supportsPipelineStatisticsQuery();
        capabilities.occlusion_query = context.supportsOcclusionQuery();
        capabilities.occlusion_query_precise =
            context.supportsPreciseOcclusionQuery();
        capabilities.timestamp_query = context.supportsGpuTimestamps();
        capabilities.sampler_anisotropy =
            context.supportsSamplerAnisotropy();
        capabilities.push_descriptor = context.supportsPushDescriptors();
        capabilities.subpass_input = !context.supportsDynamicRendering();
        capabilities.descriptor_indexing =
            context.supportsDescriptorIndexing();
        capabilities.runtime_descriptor_array =
            context.supportsRuntimeDescriptorArray();
        capabilities.descriptor_indexing_update_after_bind =
            context.supportsDescriptorUpdateAfterBind();
        capabilities.dedicated_compute_queue =
            context.supportsDedicatedCompute();
        capabilities.dedicated_transfer_queue =
            context.supportsDedicatedTransfer();
        capabilities.max_viewports = context.maxViewports();
        capabilities.max_color_attachments = context.maxColorAttachments();
        capabilities.max_sampler_anisotropy = context.maxSamplerAnisotropy();
        capabilities.max_line_width = context.maxLineWidth();

        VkPhysicalDeviceProperties2 properties2{};
        properties2.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        VkPhysicalDeviceDepthStencilResolveProperties resolve_properties{};
        resolve_properties.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES;
        properties2.pNext = &resolve_properties;
        vkGetPhysicalDeviceProperties2(context.physicalDevice(), &properties2);
        capabilities.depth_resolve =
            (resolve_properties.supportedDepthResolveModes &
             VK_RESOLVE_MODE_AVERAGE_BIT) != 0;
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(context.physicalDevice(), &properties);
        const VkSampleCountFlags sample_counts =
            properties.limits.framebufferColorSampleCounts &
            properties.limits.framebufferDepthSampleCounts;
        for (uint32_t count : {64u, 32u, 16u, 8u, 4u, 2u}) {
            if ((sample_counts & static_cast<VkSampleCountFlags>(count)) !=
                0) {
                capabilities.max_sample_count = count;
                break;
            }
        }
        return capabilities;
    }

    static FrameParams makeFrameParams(const Camera* camera,
                                       const Camera& default_camera,
                                       float elapsed_time) {
        const Camera& active = camera != nullptr ? *camera : default_camera;
        FrameParams params;
        params.view_matrix = active.view();
        params.projection_matrix = active.projection();
        params.camera_position = active.position();
        params.time_seconds = elapsed_time;
        return params;
    }

    Impl(Window* window_ref, Profile&& profile_ref);

    ~Impl();

    bool inFrame() const noexcept;

    void initServices() {
        texture_service = std::make_unique<detail::TextureService>(
            context, resource_manager);
        resource_service = std::make_unique<detail::RendererResourceService>(
            context, resource_manager, pipeline_cache, gpu_resources);
    }

    template <typename Policy, typename Before>
    Expected<void, Error> replacePolicy(const char* api,
                                        std::unique_ptr<Policy>& slot,
                                        std::unique_ptr<Policy> policy,
                                        Before&& before) {
        if (inFrame()) {
            return Error{Error::Code::PolicyChangeMidFrame,
                         std::string(api) +
                             ": cannot change policies while a frame is in "
                             "flight"};
        }
        if (!policy) {
            return Error{Error::Code::InvalidPolicyCombination,
                         std::string(api) + ": policy is null"};
        }

        if (auto prepared = before(); !prepared) {
            return prepared;
        }

        std::unique_ptr<Policy> previous = std::move(slot);
        slot = std::move(policy);
        auto validation = Impl::validateProfile(profile);
        if (!validation) {
            slot = std::move(previous);
            return validation.error();
        }
        return {};
    }

    template <typename Policy>
    Expected<void, Error> replacePolicy(const char* api,
                                        std::unique_ptr<Policy>& slot,
                                        std::unique_ptr<Policy> policy) {
        return replacePolicy(
            api, slot, std::move(policy),
            [] { return Expected<void, Error>{}; });
    }

    Window*                          window = nullptr;
    Profile                          profile;
    std::shared_ptr<ResourceManager> resource_manager;
    std::shared_ptr<detail::VulkanContext> context;
    std::unique_ptr<detail::VulkanGraphBackend> backend;
    std::shared_ptr<detail::VulkanPipelineCache> pipeline_cache;
    std::shared_ptr<detail::GpuDrivenBackend> gpu_driven;
    std::vector<std::weak_ptr<GpuResourceLifetime>> gpu_resources;
    std::unique_ptr<detail::TextureService> texture_service;
    std::unique_ptr<detail::RendererResourceService> resource_service;
    RenderGraph                      graph;
    VkQueryPool                      pass_timestamp_pool = VK_NULL_HANDLE;
    float                            timestamp_period_ns = 0.0f;
    Camera*                          camera = nullptr;
    Camera                           default_camera;
    DeviceCapabilities               capabilities;
    std::chrono::steady_clock::time_point start_time;
    bool startup_timing = false;
    bool first_frame_pending = true;
    std::chrono::steady_clock::time_point first_frame_begin;
    std::string pipeline_cache_path;
    // Declared last so the frame driver is destroyed before the services it
    // references during shutdown.
    std::unique_ptr<detail::FrameDriver> frame;
    detail::PolicyServices policy_services;
};

}  // namespace loom
