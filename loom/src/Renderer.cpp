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

        active_command_buffer =
            std::make_unique<detail::VulkanCommandBuffer>(
                frame_command_buffer != VK_NULL_HANDLE
                    ? frame_command_buffer
                    : context->commandBuffer(slot),
                context->device(), pipeline_cache.get(),
                context->cmdPushDescriptorSet(),
                static_cast<uint32_t>(slot));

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

    std::vector<RenderItem> cullVisibleItems() {
        const FrameContext frame =
            detail::ResourceFactory::makeFrameContext(frame_state);

        std::vector<uint32_t> visible_indices;
        profile.cull->cull(items, frame, frame_params, visible_indices);

        GpuCullResult gpu_cull;
        if (profile.cull->gpuResult(gpu_cull)) {
            graph.setIndirectDraw(gpu_cull.indirect_commands,
                                  gpu_cull.indirect_stride, true);
        } else {
            graph.setIndirectDraw({}, 0, false);
        }

        std::vector<RenderItem> visible_items;
        visible_items.reserve(visible_indices.size());
        for (uint32_t index : visible_indices) {
            if (index < items.size()) {
                visible_items.push_back(items[index]);
            }
        }
        return visible_items;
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

        std::vector<VkSemaphore> extra_waits;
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

        active_command_buffer.reset();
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
        std::vector<uint64_t> values(query_count, 0);
        const VkResult result = vkGetQueryPoolResults(
            context->device(), pass_timestamp_pool, base, query_count,
            values.size() * sizeof(uint64_t), values.data(),
            sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        if (result != VK_SUCCESS) {
            return;
        }

        pass_timings.clear();
        pass_timings.reserve(names.size());
        for (size_t index = 0; index < names.size(); ++index) {
            const uint64_t begin = values[index * 2];
            const uint64_t end = values[index * 2 + 1];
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
    impl->installAsyncSubmitter();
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
    impl->installAsyncSubmitter();

    return Renderer(std::move(impl));
}

Expected<MeshOwner, Error> Renderer::createMesh(MeshData mesh_data) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createMesh: renderer is empty"};
    }
    return impl_->resource_service->createMesh(std::move(mesh_data));
}

Expected<MaterialOwner, Error> Renderer::createMaterial(MaterialDesc desc) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createMaterial: renderer is empty"};
    }
    return impl_->resource_service->createMaterial(std::move(desc));
}

Expected<TextureOwner, Error> Renderer::createTexture(
    const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createTexture: renderer is empty"};
    }
    return impl_->texture_service->createTexture(desc, pixels);
}

Expected<TextureOwner, Error> Renderer::copyTexture(TextureHandle source) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::copyTexture: source texture is empty"};
    }
    return impl_->texture_service->copyTexture(source);
}

Expected<void, Error> Renderer::blitTexture(TextureHandle source,
                                            TextureHandle destination) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::blitTexture: texture is empty"};
    }
    return impl_->texture_service->blitTexture(source, destination);
}

Expected<void, Error> Renderer::clearTexture(TextureHandle texture,
                                             glm::vec4 color) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::clearTexture: texture is empty"};
    }
    return impl_->texture_service->clearTexture(texture, color);
}

Expected<std::vector<std::byte>, Error> Renderer::readTexture(
    TextureHandle texture) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readTexture: texture is empty"};
    }
    return impl_->texture_service->readTexture(texture);
}

Expected<void, Error> Renderer::saveTexture(TextureHandle texture,
                                            const std::string& path) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::saveTexture: texture is empty"};
    }
    return impl_->texture_service->saveTexture(texture, path);
}

Expected<BufferOwner, Error> Renderer::createBuffer(
    const BufferDesc& desc, std::span<const std::byte> data) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBuffer: renderer is empty"};
    }
    return impl_->resource_service->createBuffer(desc, data);
}

Expected<void, Error> Renderer::updateBuffer(BufferHandle buffer,
                                             std::span<const std::byte> data,
                                             uint64_t offset) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::updateBuffer: buffer is empty"};
    }
    return impl_->resource_service->updateBuffer(buffer, data, offset);
}

Expected<void, Error> Renderer::updateMaterialSamplers(
    MaterialHandle material, uint32_t binding,
    std::span<const SamplerDesc> samplers) {
    if (impl_ == nullptr || impl_->context == nullptr || !material) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: invalid material"};
    }
    if (impl_->frame_begun) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::updateMaterialSamplers: call outside a frame"};
    }
    const uint32_t capacity = material.get()->samplerCapacity(binding);
    if (capacity == 0) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: binding is not an "
                     "image view"};
    }
    if (samplers.size() > capacity) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: sampler count exceeds "
                     "the binding capacity"};
    }

    auto& gpu = detail::ResourceFactory::materialGpuData(*material.get());
    if (!gpu.bind_mutex) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::updateMaterialSamplers: material has no GPU "
                     "state"};
    }
    std::lock_guard<std::mutex> bind_lock(*gpu.bind_mutex);
    detail::MaterialSampler* entry = nullptr;
    for (detail::MaterialSampler& candidate : gpu.samplers) {
        if (candidate.binding == binding) {
            entry = &candidate;
            break;
        }
    }
    if (entry == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: binding is not "
                     "initialized"};
    }

    std::vector<void*> created;
    created.reserve(samplers.size());
    for (const SamplerDesc& desc : samplers) {
        void* sampler = detail::createVulkanSampler(*impl_->context, desc);
        if (sampler == nullptr) {
            for (void* existing : created) {
                vkDestroySampler(impl_->context->device(),
                                 reinterpret_cast<VkSampler>(existing),
                                 nullptr);
            }
            return Error{Error::Code::VulkanCreationFailed,
                         "Renderer::updateMaterialSamplers: vkCreateSampler "
                         "failed"};
        }
        created.push_back(sampler);
    }

    if (!entry->element_samplers) {
        entry->element_samplers = std::make_shared<std::vector<void*>>();
    }
    (void)impl_->context->waitIdle();
    for (void* existing : *entry->element_samplers) {
        vkDestroySampler(impl_->context->device(),
                         reinterpret_cast<VkSampler>(existing), nullptr);
    }
    entry->element_samplers->assign(created.begin(), created.end());
    return {};
}

Expected<AsyncBufferUpload, Error> Renderer::uploadBufferAsync(
    const BufferDesc& desc, std::span<const std::byte> data) {
    if (impl_ == nullptr || impl_->resource_service == nullptr ||
        impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadBufferAsync: renderer is empty"};
    }
    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore semaphore = VK_NULL_HANDLE;
    if (vkCreateSemaphore(impl_->context->device(), &semaphore_info, nullptr,
                          &semaphore) != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadBufferAsync: vkCreateSemaphore failed"};
    }
    uint64_t token = 0;
    auto buffer = impl_->resource_service->uploadBufferAsync(
        desc, data, token, semaphore);
    if (!buffer) {
        vkDestroySemaphore(impl_->context->device(), semaphore, nullptr);
        return buffer.error();
    }
    if (token != 0) {
        impl_->pending_upload_waits.push_back({semaphore, token});
    } else {
        vkDestroySemaphore(impl_->context->device(), semaphore, nullptr);
    }
    return AsyncBufferUpload{std::move(*buffer), token};
}

Expected<AsyncTextureUpload, Error> Renderer::uploadTextureAsync(
    const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (impl_ == nullptr || impl_->texture_service == nullptr ||
        impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadTextureAsync: renderer is empty"};
    }
    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore semaphore = VK_NULL_HANDLE;
    if (vkCreateSemaphore(impl_->context->device(), &semaphore_info, nullptr,
                          &semaphore) != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadTextureAsync: vkCreateSemaphore failed"};
    }
    uint64_t token = 0;
    auto texture = impl_->texture_service->createTextureAsync(
        desc, pixels, token, semaphore);
    if (!texture) {
        vkDestroySemaphore(impl_->context->device(), semaphore, nullptr);
        return texture.error();
    }
    if (token != 0) {
        impl_->pending_upload_waits.push_back({semaphore, token});
    } else {
        vkDestroySemaphore(impl_->context->device(), semaphore, nullptr);
    }
    return AsyncTextureUpload{std::move(*texture), token};
}

Expected<void, Error> Renderer::waitAsyncUpload(uint64_t token) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::waitAsyncUpload: renderer is empty"};
    }
    if (token == 0) {
        return {};
    }
    auto waited = impl_->context->waitAsync(token);
    if (!waited &&
        waited.error().code == Error::Code::InvalidLifetimeToken) {
        // pollAsyncUploads() already reclaimed the completed job.
        return {};
    }
    return waited;
}

void Renderer::pollAsyncUploads() {
    if (impl_ != nullptr && impl_->context != nullptr) {
        impl_->context->pollAsync();
    }
}

Expected<uint64_t, Error> Renderer::enqueueAsyncCompute(
    const std::function<void(CommandBuffer&)>& record) {
    if (impl_ == nullptr || impl_->context == nullptr || impl_->pipeline_cache == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::enqueueAsyncCompute: renderer is empty"};
    }
    detail::VulkanContext* context = impl_->context.get();
    detail::VulkanPipelineCache* cache = impl_->pipeline_cache.get();
    return context->submitAsync(
        detail::VulkanContext::AsyncQueue::Compute,
        [record, context, cache](VkCommandBuffer command_buffer) {
            detail::VulkanCommandBuffer wrapper(
                command_buffer, context->device(), cache,
                context->cmdPushDescriptorSet());
            record(wrapper);
        });
}

Expected<void, Error> Renderer::waitAsyncCompute(uint64_t token) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::waitAsyncCompute: renderer is empty"};
    }
    if (token == 0) {
        return {};
    }
    auto waited = impl_->context->waitAsync(token);
    if (!waited &&
        waited.error().code == Error::Code::InvalidLifetimeToken) {
        return {};
    }
    return waited;
}

Expected<RecordedCommandsOwner, Error> Renderer::createRecordedCommands() {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createRecordedCommands: renderer is empty"};
    }
    return impl_->resource_service->createRecordedCommands();
}

Expected<void, Error> Renderer::recordCommands(
    RecordedCommandsHandle commands,
    const std::function<void(CommandBuffer&, const FrameParams&)>& record,
    const FrameParams& params) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::recordCommands: command buffer is empty"};
    }
    return impl_->resource_service->recordCommands(commands, record, params);
}

Expected<BufferViewOwner, Error> Renderer::createBufferView(
    const BufferViewDesc& desc) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBufferView: renderer is empty"};
    }
    return impl_->resource_service->createBufferView(desc);
}

Expected<QueryPoolOwner, Error> Renderer::createQueryPool(
    const QueryPoolDesc& desc) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createQueryPool: renderer is empty"};
    }
    return impl_->resource_service->createQueryPool(
        desc, impl_->capabilities.pipeline_statistics_query);
}

Expected<std::vector<uint64_t>, Error> Renderer::readQueryPool(
    QueryPoolHandle pool) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readQueryPool: query pool is empty"};
    }
    return impl_->resource_service->readQueryPool(pool);
}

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
        self.submitFrame();
    }
    self.finalizeFrame();
}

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
