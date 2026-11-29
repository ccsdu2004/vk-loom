#include <loom/Renderer.h>

#include <loom/BoundingBox.h>
#include <loom/Camera.h>
#include <loom/Window.h>
#include <loom/internal/Buffer.h>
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

    Impl(Window* window_ref, Profile&& profile_ref)
        : window(window_ref),
          profile(std::move(profile_ref)),
          resource_manager(std::make_shared<ResourceManager>()),
          graph(detail::ResourceFactory::makeRenderGraph(*profile.submit)),
          start_time(std::chrono::steady_clock::now()) {
        resource_manager->setLifetimePolicy(profile.lifetime.get());
    }

    ~Impl() {
        if (auto* binding = detail::asGpuCullBackendBinding(*profile.cull)) {
            binding->setGpuDrivenBackend(nullptr);
        }
        if (context != nullptr) {
            (void)context->waitIdle();
        }
        const auto destroy_wait = [&](const AsyncWait& wait) {
            if (context != nullptr) {
                (void)context->waitAsync(wait.token);
                vkDestroySemaphore(context->device(), wait.semaphore, nullptr);
            }
        };
        for (const AsyncWait& wait : pending_upload_waits) {
            destroy_wait(wait);
        }
        pending_upload_waits.clear();
        for (auto& waits : async_waits) {
            for (const AsyncWait& wait : waits) {
                destroy_wait(wait);
            }
            waits.clear();
        }
        if (resource_manager != nullptr) {
            resource_manager->deletionQueue().process(
                std::numeric_limits<uint64_t>::max());
        }
        for (const auto& resource : gpu_resources) {
            if (auto locked = resource.lock()) {
                locked->release();
            }
        }
        gpu_resources.clear();

        if (context != nullptr && item_transform_token) {
            context->destroyBuffer(item_transform_allocation);
            item_transform_token.reset();
        }

        if (context != nullptr && pass_timestamp_pool != VK_NULL_HANDLE) {
            vkDestroyQueryPool(context->device(), pass_timestamp_pool,
                               nullptr);
            pass_timestamp_pool = VK_NULL_HANDLE;
        }

        if (profile.sync) {
            for (size_t index = 0; index < frame_sync_valid.size(); ++index) {
                if (frame_sync_valid[index]) {
                    profile.sync->destroyFrameSync(frame_syncs[index]);
                    frame_sync_valid[index] = false;
                }
            }
            profile.sync.reset();
        }

        if (profile.command_pool) {
            for (size_t index = 0; index < command_pool_valid.size(); ++index) {
                if (command_pool_valid[index]) {
                    profile.command_pool->release(
                        command_pool_tokens[index]);
                    command_pool_valid[index] = false;
                }
            }
            profile.command_pool.reset();
        }
    }

    bool ensureItemTransformCapacity(uint32_t count) {
        if (count <= item_transform_capacity && item_transform_token) {
            return true;
        }
        if (context == nullptr) {
            return false;
        }

        const uint32_t capacity = std::max(count, 64u);
        auto created = context->createMappedBuffer(
            static_cast<uint64_t>(capacity) * sizeof(glm::mat4),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (!created) {
            return false;
        }

        if (item_transform_token) {
            detail::BufferAllocation previous = item_transform_allocation;
            std::weak_ptr<detail::VulkanContext> weak_context = context;
            resource_manager->deletionQueue().push(
                [weak_context, previous]() mutable {
                    if (auto locked = weak_context.lock()) {
                        locked->destroyBuffer(previous);
                    }
                });
        }
        item_transform_allocation = *created;
        item_transform_capacity = capacity;
        item_transform_token =
            std::make_unique<Buffer>("frame.item_transforms");
        item_transform_token->setNativeHandle(
            reinterpret_cast<void*>(item_transform_allocation.buffer));
        item_transform_token->setNativeMemory(
            reinterpret_cast<void*>(item_transform_allocation.memory));
        item_transform_token->setMappedData(item_transform_allocation.mapped);
        item_transform_token->setSizeBytes(item_transform_allocation.size);
        return true;
    }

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
        if (in_frame) {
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

    bool recreateSwapchainForFrame() {
        if (window == nullptr) {
            return true;
        }

        const uint32_t width = window->width();
        const uint32_t height = window->height();
        if (width == 0 || height == 0) {
            return true;
        }
        if (width == context->extent().width &&
            height == context->extent().height &&
            !context->recreatePending()) {
            return true;
        }

        bool swapchain_recreated = false;
        auto recreated = context->recreate(width, height,
                                           &swapchain_recreated);
        if (!recreated) {
            std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                         recreated.error().message.c_str());
            items.clear();
            return false;
        }
        if (swapchain_recreated) {
            backend->onSwapchainRecreated();
        }
        return true;
    }

    void prepareFrameSlot() {
        slot = frame_index % detail::VulkanContext::kMaxFramesInFlight;

        if (frame_sync_valid[slot]) {
            profile.sync->waitForFrame(frame_syncs[slot]);
            // The slot's previous frame is now complete. External sync has no
            // completion signal the framework can observe, so only advance the
            // retire watermark for policies that actually wait.
            if (!profile.sync->supportsExternalInjection()) {
                completed_retire_value =
                    std::max(completed_retire_value, frame_retire_values[slot]);
            }
            profile.sync->destroyFrameSync(frame_syncs[slot]);
            frame_sync_valid[slot] = false;
        }

        for (const AsyncWait& wait : async_waits[slot]) {
            if (context != nullptr) {
                (void)context->waitAsync(wait.token);
                vkDestroySemaphore(context->device(), wait.semaphore,
                                   nullptr);
            }
        }
        async_waits[slot].clear();
        if (context != nullptr) {
            context->pollAsync();
        }

        if (command_pool_valid[slot]) {
            auto reset = profile.command_pool->reset(command_pool_tokens[slot],
                                                     retire_value);
            if (!reset) {
                std::fprintf(stderr,
                             "loom: Renderer::beginFrame: command pool reset "
                             "failed: %s\n",
                             reset.error().message.c_str());
                (void)context->waitIdle();
                profile.command_pool->release(command_pool_tokens[slot]);
                command_pool_valid[slot] = false;
            }
        }

        if (!command_pool_valid[slot]) {
            auto token = profile.command_pool->acquire(frame_index);
            if (token) {
                command_pool_tokens[slot] = *token;
                command_pool_valid[slot] = true;
            } else {
                std::fprintf(stderr,
                             "loom: Renderer::beginFrame: command pool "
                             "acquire failed: %s\n",
                             token.error().message.c_str());
            }
        }
    }

    bool acquireFrameImage() {
        VkFence wait_fence = VK_NULL_HANDLE;
        if (auto* sync = detail::asVulkanSyncPolicy(*profile.sync)) {
            wait_fence = sync->fenceForSlot(slot);
        }

        VkCommandPool command_pool = VK_NULL_HANDLE;
        frame_command_buffer = VK_NULL_HANDLE;
        if (command_pool_valid[slot]) {
            if (auto* policy =
                    detail::asVulkanCommandPoolPolicy(*profile.command_pool)) {
                command_pool = policy->pool(command_pool_tokens[slot]);
                frame_command_buffer =
                    policy->commandBuffer(command_pool_tokens[slot]);
            }
        }

        auto image = context->beginFrame(slot, wait_fence, command_pool,
                                         frame_command_buffer);
        if (!image) {
            std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                         image.error().message.c_str());
            items.clear();
            return false;
        }
        image_index = *image;
        return true;
    }

    void readPassTimingsIfReady() {
        if (pass_timestamp_pool != VK_NULL_HANDLE && pass_timing_valid[slot]) {
            readPassTimings(slot);
            pass_timing_valid[slot] = false;
        }
    }

    void installAsyncSubmitter() {
        graph.setAsyncSubmitter(
            [this](const std::function<void(CommandBuffer&)>& record)
                -> Expected<void, Error> {
                if (context == nullptr || pipeline_cache == nullptr) {
                    return Error{Error::Code::VulkanCreationFailed,
                                 "Renderer: async submitter is not ready"};
                }
                VkSemaphoreCreateInfo semaphore_info{};
                semaphore_info.sType =
                    VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
                VkSemaphore semaphore = VK_NULL_HANDLE;
                if (vkCreateSemaphore(context->device(), &semaphore_info,
                                      nullptr, &semaphore) != VK_SUCCESS) {
                    return Error{Error::Code::VulkanCreationFailed,
                                 "Renderer: vkCreateSemaphore failed"};
                }
                auto token = context->submitAsync(
                    detail::VulkanContext::AsyncQueue::Compute,
                    [this, record](VkCommandBuffer command_buffer) {
                        detail::VulkanCommandBuffer wrapper(
                            command_buffer, context->device(),
                            pipeline_cache.get(),
                            context->cmdPushDescriptorSet());
                        record(wrapper);
                    },
                    {}, semaphore);
                if (!token) {
                    vkDestroySemaphore(context->device(), semaphore, nullptr);
                    return token.error();
                }
                async_waits[slot].push_back({semaphore, *token});
                return {};
            });
    }

    void createFrameSync() {
        frame_timeline_value = static_cast<uint64_t>(frame_index) + 1;
        auto sync = profile.sync->createFrameSync(static_cast<uint32_t>(slot));
        if (sync) {
            frame_syncs[slot] = *sync;
            frame_sync_valid[slot] = true;
            frame_timeline_value = frame_syncs[slot].timeline_value;
        } else {
            std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                         sync.error().message.c_str());
        }
    }

    void publishFrameState() {
        backend->setFrameImage(image_index);
        ++frame_index;
        in_frame = true;
        frame_begun = true;

        const float elapsed = std::chrono::duration<float>(
                                  std::chrono::steady_clock::now() - start_time)
                                  .count();
        const VkExtent2D extent = context->extent();
        const float aspect =
            extent.height > 0
                ? static_cast<float>(extent.width) /
                      static_cast<float>(extent.height)
                : 1.0f;
        default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
        frame_params = Impl::makeFrameParams(camera, default_camera, elapsed);

        const VkCommandBuffer native_command_buffer =
            frame_command_buffer != VK_NULL_HANDLE
                ? frame_command_buffer
                : context->commandBuffer(slot);
        if (!active_command_buffer) {
            active_command_buffer =
                std::make_unique<detail::VulkanCommandBuffer>(
                    native_command_buffer, context->device(),
                    pipeline_cache.get(), context->cmdPushDescriptorSet(),
                    static_cast<uint32_t>(slot));
        } else {
            active_command_buffer->reset(
                native_command_buffer, context->device(),
                pipeline_cache.get(), context->cmdPushDescriptorSet(),
                static_cast<uint32_t>(slot));
        }

        ++retire_value;
        frame_retire_values[slot] = retire_value;
        frame_state.timeline_value = frame_timeline_value;
        frame_state.swapchain_image_index = image_index;
        frame_state.frame_index = frame_index;
        frame_state.elapsed_time = elapsed;
        frame_state.frame_params = &frame_params;
        frame_state.command_buffer = active_command_buffer.get();
        frame_state.gpu_pass_timings = &pass_timings;
        frame_state.deletion_queue = &resource_manager->deletionQueue();
        resource_manager->setCurrentRetireValue(retire_value);
    }

    std::span<const RenderItem> cullVisibleItems() {
        const FrameContext frame =
            detail::ResourceFactory::makeFrameContext(frame_state);

        cull_indices.clear();
        profile.cull->cull(items, frame, frame_params, cull_indices);

        GpuCullResult gpu_cull;
        if (profile.cull->gpuResult(gpu_cull)) {
            graph.setIndirectDraw(gpu_cull.indirect_commands,
                                  gpu_cull.indirect_stride, true);
        } else {
            graph.setIndirectDraw({}, 0, false);
        }

        culled_items.clear();
        culled_items.reserve(cull_indices.size());
        for (uint32_t index : cull_indices) {
            if (index < items.size()) {
                culled_items.push_back(items[index]);
            }
        }
        return std::span<const RenderItem>(culled_items.data(),
                                           culled_items.size());
    }

    void prepareItemTransforms(std::span<const RenderItem> visible_items) {
        bool needs_item_transforms = false;
        for (const RenderItem& item : visible_items) {
            if (item.material &&
                item.material.get()->itemTransformBinding() >= 0) {
                needs_item_transforms = true;
                break;
            }
        }

        if (!needs_item_transforms) {
            graph.setItemTransforms({});
            return;
        }

        if (!ensureItemTransformCapacity(
                static_cast<uint32_t>(visible_items.size()))) {
            std::fprintf(stderr,
                         "loom: Renderer::endFrame: failed to allocate "
                         "per-item transform buffer\n");
            graph.setItemTransforms({});
            return;
        }

        auto* destination =
            static_cast<glm::mat4*>(item_transform_allocation.mapped);
        for (size_t index = 0; index < visible_items.size(); ++index) {
            destination[index] = visible_items[index].world_transform;
        }

        EscapeHatch escape = active_command_buffer->escapeHatch();
        auto native =
            reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
        if (native != VK_NULL_HANDLE) {
            VkBufferMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
            barrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.buffer = item_transform_allocation.buffer;
            barrier.offset = 0;
            barrier.size = VK_WHOLE_SIZE;
            vkCmdPipelineBarrier(
                native, VK_PIPELINE_STAGE_HOST_BIT,
                VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                0, 0, nullptr, 1, &barrier, 0, nullptr);
        }

        BorrowedResource<Buffer> borrowed(item_transform_token.get());
        BufferHandle transform_handle(borrowed);
        graph.setItemTransforms(transform_handle);
    }

    void recordFrame(std::span<const RenderItem> visible_items) {
        VkCommandBuffer timing_buffer = VK_NULL_HANDLE;
        uint32_t timing_base = 0;
        if (pass_timestamp_pool != VK_NULL_HANDLE) {
            EscapeHatch escape = active_command_buffer->escapeHatch();
            timing_buffer =
                reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
        }
        if (timing_buffer != VK_NULL_HANDLE) {
            timing_base = slot * kMaxTimedPasses * 2;
            vkCmdResetQueryPool(timing_buffer, pass_timestamp_pool, timing_base,
                                kMaxTimedPasses * 2);
            pass_timing_names[slot].clear();
            graph.setPassTimingCallback([this, timing_buffer,
                                         timing_base](uint32_t pass_index,
                                                      const std::string& name,
                                                      bool begin) {
                if (pass_index >= kMaxTimedPasses) {
                    return;
                }
                if (begin) {
                    std::vector<std::string>& names = pass_timing_names[slot];
                    if (names.size() <= pass_index) {
                        names.resize(pass_index + 1);
                    }
                    names[pass_index] = name;
                    vkCmdWriteTimestamp(
                        timing_buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        pass_timestamp_pool, timing_base + pass_index * 2);
                } else {
                    vkCmdWriteTimestamp(
                        timing_buffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                        pass_timestamp_pool,
                        timing_base + pass_index * 2 + 1);
                }
            });
        }

        const bool compiled = graph.compile();
        if (compiled) {
            graph.execute(*active_command_buffer, frame_params, visible_items,
                          &resource_manager->deletionQueue());
        }
        frame_failed = !compiled || !graph.lastError().empty();
        if (frame_failed) {
            std::fprintf(stderr,
                         "loom: Renderer::endFrame: graph frame failed: %s\n",
                         graph.lastError().c_str());
        }
        graph.setPassTimingCallback({});
        if (timing_buffer != VK_NULL_HANDLE &&
            !pass_timing_names[slot].empty()) {
            pass_timing_valid[slot] = true;
        }

        if (!context->headless() && !frame_failed) {
            backend->preparePresent(*active_command_buffer, image_index);
        }
    }

    void submitFrame() {
        VkSemaphore signal_timeline = VK_NULL_HANDLE;
        uint64_t signal_value = 0;
        if (frame_sync_valid[slot]) {
            signal_timeline = reinterpret_cast<VkSemaphore>(
                frame_syncs[slot].signal_semaphore);
            signal_value = frame_syncs[slot].timeline_value;
        }

        VkFence signal_fence = VK_NULL_HANDLE;
        if (auto* sync = detail::asVulkanSyncPolicy(*profile.sync)) {
            signal_fence = sync->fenceForSlot(slot);
        }

        VkCommandBuffer command_buffer = VK_NULL_HANDLE;
        if (command_pool_valid[slot]) {
            if (auto* policy =
                    detail::asVulkanCommandPoolPolicy(*profile.command_pool)) {
                command_buffer = policy->commandBuffer(command_pool_tokens[slot]);
            }
        }

        auto& extra_waits = extra_waits_scratch;
        extra_waits.clear();
        extra_waits.reserve(async_waits[slot].size() +
                            pending_upload_waits.size());
        for (const AsyncWait& wait : async_waits[slot]) {
            extra_waits.push_back(wait.semaphore);
        }
        for (const AsyncWait& wait : pending_upload_waits) {
            extra_waits.push_back(wait.semaphore);
        }

        bool frame_submitted = false;
        auto submitted = context->endFrame(
            slot, image_index, signal_timeline, signal_value, signal_fence,
            command_buffer, extra_waits, &frame_submitted, !frame_failed);
        if (frame_submitted) {
            // The GPU submission happened. This is also the case when only
            // presentation failed, so keep the frame sync and mark the command
            // pool as submitted.
            if (frame_sync_valid[slot]) {
                (void)profile.sync->submitAndSignal(frame_syncs[slot]);
            }
            if (command_pool_valid[slot]) {
                profile.command_pool->markSubmitted(command_pool_tokens[slot],
                                                    retire_value);
            }
            for (AsyncWait& wait : pending_upload_waits) {
                async_waits[slot].push_back(wait);
            }
            pending_upload_waits.clear();
        } else {
            // No submission happened; the context re-signaled the slot fence.
            // Drop this frame's sync token so the next frame starts cleanly.
            if (frame_sync_valid[slot]) {
                profile.sync->destroyFrameSync(frame_syncs[slot]);
                frame_sync_valid[slot] = false;
            }
        }
        if (!submitted) {
            std::fprintf(stderr, "loom: Renderer::endFrame: %s\n",
                         submitted.error().message.c_str());
        }
        frame_begun = false;
    }

    void finalizeFrame() {
        // Only free resources whose frame has actually completed on the GPU.
        // `completed_retire_value` is advanced in prepareFrameSlot() after the
        // reused slot's frame sync has been waited on.
        profile.lifetime->collectGarbage(resource_manager->deletionQueue(),
                                         completed_retire_value);

        // Drop expired GPU-resource registrations so long-running renderers do
        // not accumulate one weak entry per mesh/material ever created.
        gpu_resources.erase(
            std::remove_if(
                gpu_resources.begin(), gpu_resources.end(),
                [](const std::weak_ptr<GpuResourceLifetime>& resource) {
                    return resource.expired();
                }),
            gpu_resources.end());

        if (active_command_buffer) {
            active_command_buffer->reset(VK_NULL_HANDLE, VK_NULL_HANDLE,
                                         nullptr, nullptr, 0);
        }
        frame_command_buffer = VK_NULL_HANDLE;
        frame_state.command_buffer = nullptr;
        frame_state.deletion_queue = nullptr;
        frame_state.frame_params = nullptr;
        frame_state.gpu_pass_timings = nullptr;
        frame_state.timeline_value = 0;
        frame_state.swapchain_image_index = 0;
        frame_state.frame_index = 0;
        frame_state.elapsed_time = 0.0f;
        items.clear();
        in_frame = false;
    }

    void readPassTimings(uint32_t frame_slot) {
        if (context == nullptr || pass_timestamp_pool == VK_NULL_HANDLE) {
            return;
        }
        const std::vector<std::string>& names = pass_timing_names[frame_slot];
        if (names.empty()) {
            return;
        }

        const uint32_t base = frame_slot * kMaxTimedPasses * 2;
        const uint32_t query_count =
            static_cast<uint32_t>(names.size()) * 2;
        pass_timing_values.assign(query_count, 0);
        const VkResult result = vkGetQueryPoolResults(
            context->device(), pass_timestamp_pool, base, query_count,
            pass_timing_values.size() * sizeof(uint64_t),
            pass_timing_values.data(), sizeof(uint64_t),
            VK_QUERY_RESULT_64_BIT);
        if (result != VK_SUCCESS) {
            return;
        }

        pass_timings.clear();
        pass_timings.reserve(names.size());
        for (size_t index = 0; index < names.size(); ++index) {
            const uint64_t begin = pass_timing_values[index * 2];
            const uint64_t end = pass_timing_values[index * 2 + 1];
            GpuPassTiming timing;
            timing.name = names[index];
            if (end >= begin) {
                timing.seconds =
                    static_cast<float>(end - begin) * timestamp_period_ns *
                    1.0e-9f;
            }
            pass_timings.push_back(std::move(timing));
        }
    }

    Window*                          window = nullptr;
    bool                             window_shown = false;
    Profile                          profile;
    std::shared_ptr<ResourceManager> resource_manager;
    std::shared_ptr<detail::VulkanContext> context;
    std::unique_ptr<detail::VulkanGraphBackend> backend;
    std::shared_ptr<detail::VulkanPipelineCache> pipeline_cache;
    std::shared_ptr<detail::VulkanGpuDrivenBackend> gpu_driven;
    std::vector<std::weak_ptr<GpuResourceLifetime>> gpu_resources;
    std::unique_ptr<detail::TextureService> texture_service;
    std::unique_ptr<detail::RendererResourceService> resource_service;
    detail::BufferAllocation         item_transform_allocation;
    std::unique_ptr<Buffer>          item_transform_token;
    uint32_t                         item_transform_capacity = 0;
    RenderGraph                      graph;
    std::unique_ptr<detail::VulkanCommandBuffer> active_command_buffer;
    VkCommandBuffer                              frame_command_buffer =
        VK_NULL_HANDLE;

    VkQueryPool                                          pass_timestamp_pool =
        VK_NULL_HANDLE;
    float                                                timestamp_period_ns = 0.0f;
    std::array<bool, detail::VulkanContext::kMaxFramesInFlight>
        pass_timing_valid{};
    std::array<std::vector<std::string>,
               detail::VulkanContext::kMaxFramesInFlight> pass_timing_names;
    std::vector<GpuPassTiming>                           pass_timings;

    Camera*                  camera = nullptr;
    Camera                   default_camera;
    DeviceCapabilities       capabilities;
    std::vector<RenderItem>  items;
    // Reused across frames so culling does not allocate per frame.
    std::vector<uint32_t>    cull_indices;
    std::vector<RenderItem>  culled_items;
    std::vector<VkSemaphore> extra_waits_scratch;
    std::vector<uint64_t>    pass_timing_values;
    detail::FrameContextState frame_state;
    FrameParams               frame_params;
    std::array<FrameSync, detail::VulkanContext::kMaxFramesInFlight>
        frame_syncs{};
    std::array<bool, detail::VulkanContext::kMaxFramesInFlight>
        frame_sync_valid{};
    std::array<CommandPoolToken, detail::VulkanContext::kMaxFramesInFlight>
        command_pool_tokens{};
    std::array<bool, detail::VulkanContext::kMaxFramesInFlight>
        command_pool_valid{};

    struct AsyncWait {
        VkSemaphore semaphore = VK_NULL_HANDLE;
        uint64_t    token = 0;
    };
    std::array<std::vector<AsyncWait>,
               detail::VulkanContext::kMaxFramesInFlight> async_waits;
    // Upload semaphores that have not yet been consumed by a graphics submit.
    std::vector<AsyncWait> pending_upload_waits;

    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point last_frame_time{};
    bool                                  has_last_frame_time = false;
    uint32_t frame_index = 0;
    uint64_t retire_value = 0;
    uint64_t frame_timeline_value = 0;
    uint64_t completed_retire_value = 0;
    std::array<uint64_t, detail::VulkanContext::kMaxFramesInFlight>
        frame_retire_values{};
    uint32_t slot = 0;
    uint32_t image_index = 0;
    bool     in_frame = false;
    bool     frame_begun = false;
    bool     frame_failed = false;
};

}  // namespace loom
