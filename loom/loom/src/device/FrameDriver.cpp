#include <loom/internal/FrameDriver.h>

#include <loom/internal/RendererImpl.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>

#include "device/VulkanContext.h"
#include "device/VulkanGraphBackend.h"
#include "device/VulkanPipelineCache.h"
#include "policy/CommandPoolPoliciesInternal.h"
#include "policy/SyncPoliciesInternal.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <limits>
#include <thread>
#include <utility>

namespace loom::detail {

namespace {

constexpr uint32_t kMaxTimedPasses = 32;

}  // namespace

FrameDriver::FrameDriver(Renderer::Impl& host) noexcept : host_(host) {}

FrameDriver::~FrameDriver() {
    const auto destroy_wait = [this](const AsyncWait& wait) {
        if (host_.context != nullptr) {
            (void)host_.context->waitAsync(wait.token);
            vkDestroySemaphore(host_.context->device(), wait.semaphore,
                               nullptr);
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

    if (host_.profile.sync) {
        for (size_t index = 0; index < frame_sync_valid.size(); ++index) {
            if (frame_sync_valid[index]) {
                host_.profile.sync->destroyFrameSync(frame_syncs[index]);
                frame_sync_valid[index] = false;
            }
        }
    }

    if (host_.profile.command_pool) {
        for (size_t index = 0; index < command_pool_valid.size(); ++index) {
            if (command_pool_valid[index]) {
                host_.profile.command_pool->release(
                    command_pool_tokens[index]);
                command_pool_valid[index] = false;
            }
        }
    }

    if (host_.context != nullptr && item_transform_token) {
        host_.context->destroyBuffer(item_transform_allocation);
        item_transform_token.reset();
    }
}

FrameContext FrameDriver::beginFrame() {
    if (in_frame) {
        std::fprintf(stderr,
                     "loom: Renderer::beginFrame: a frame is already open\n");
        return FrameContext(nullptr);
    }
    if (host_.context == nullptr) {
        return FrameContext(nullptr);
    }

    if (const uint32_t limit = host_.profile.present->frameRateLimit();
        limit > 0) {
        const auto now = std::chrono::steady_clock::now();
        if (has_last_frame_time) {
            const auto interval = std::chrono::duration_cast<
                std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(
                    1.0 / static_cast<double>(limit)));
            std::this_thread::sleep_until(last_frame_time + interval);
        }
        last_frame_time = std::chrono::steady_clock::now();
        has_last_frame_time = true;
    }

    if (!recreateSwapchainForFrame()) {
        return FrameContext(nullptr);
    }
    if (!prepareFrameSlot()) {
        return FrameContext(nullptr);
    }
    if (!acquireFrameImage()) {
        return FrameContext(nullptr);
    }
    readPassTimingsIfReady();
    createFrameSync();
    publishFrameState();
    return ResourceFactory::makeFrameContext(frame_state);
}

void FrameDriver::endFrame() {
    if (!in_frame) {
        std::fprintf(stderr, "loom: Renderer::endFrame: no frame is open\n");
        return;
    }

    if (frame_begun) {
        auto visible_items = cullVisibleItems();
        prepareItemTransforms(visible_items);
        recordFrame(visible_items);
        // Show the window only once the first frame has been recorded. This
        // keeps the window hidden during device/asset/pipeline initialization
        // and presents directly into a visible surface, avoiding a white flash.
        if (host_.window != nullptr && !window_shown && !frame_failed) {
            host_.window->show();
            window_shown = true;
        }
        submitFrame();
    }
    finalizeFrame();
}

void FrameDriver::addItem(RenderItem item) {
    items.push_back(std::move(item));
}

void FrameDriver::addItems(std::span<const RenderItem> incoming) {
    items.insert(items.end(), incoming.begin(), incoming.end());
}

std::span<const GpuPassTiming> FrameDriver::gpuPassTimings() const noexcept {
    return pass_timings;
}

bool FrameDriver::inFrame() const noexcept {
    return in_frame;
}

bool FrameDriver::frameBegun() const noexcept {
    return frame_begun;
}

bool FrameDriver::recreateSwapchainForFrame() {
    if (host_.window == nullptr) {
        return true;
    }

    const uint32_t width = host_.window->width();
    const uint32_t height = host_.window->height();
    if (width == 0 || height == 0) {
        return true;
    }
    if (width == host_.context->extent().width &&
        height == host_.context->extent().height &&
        !host_.context->recreatePending()) {
        return true;
    }

    bool swapchain_recreated = false;
    auto recreated = host_.context->recreate(width, height,
                                             &swapchain_recreated);
    if (!recreated) {
        std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                     recreated.error().message.c_str());
        items.clear();
        return false;
    }
    if (swapchain_recreated) {
        host_.backend->onSwapchainRecreated();
    }
    return true;
}

bool FrameDriver::prepareFrameSlot() {
    slot = frame_index % VulkanContext::kMaxFramesInFlight;

    if (frame_sync_valid[slot]) {
        auto waited = host_.profile.sync->waitForFrame(frame_syncs[slot]);
        if (!waited) {
            std::fprintf(stderr,
                         "loom: Renderer::beginFrame: frame sync wait failed: "
                         "%s\n",
                         waited.error().message.c_str());
            return false;
        }
        // The slot's previous frame is now complete. External sync has no
        // completion signal the framework can observe, so only advance the
        // retire watermark for policies that actually wait.
        if (!host_.profile.sync->supportsExternalInjection()) {
            completed_retire_value =
                std::max(completed_retire_value, frame_retire_values[slot]);
        }
        host_.profile.sync->destroyFrameSync(frame_syncs[slot]);
        frame_sync_valid[slot] = false;
    }

    for (const AsyncWait& wait : async_waits[slot]) {
        if (host_.context != nullptr) {
            (void)host_.context->waitAsync(wait.token);
            vkDestroySemaphore(host_.context->device(), wait.semaphore,
                               nullptr);
        }
    }
    async_waits[slot].clear();
    if (host_.context != nullptr) {
        host_.context->pollAsync();
    }

    if (command_pool_valid[slot]) {
        auto reset = host_.profile.command_pool->reset(
            command_pool_tokens[slot], retire_value);
        if (!reset) {
            std::fprintf(stderr,
                         "loom: Renderer::beginFrame: command pool reset "
                         "failed: %s\n",
                         reset.error().message.c_str());
            (void)host_.context->waitIdle();
            host_.profile.command_pool->release(command_pool_tokens[slot]);
            command_pool_valid[slot] = false;
        }
    }

    if (!command_pool_valid[slot]) {
        auto token = host_.profile.command_pool->acquire(frame_index);
        if (token) {
            command_pool_tokens[slot] = *token;
            command_pool_valid[slot] = true;
        } else {
            std::fprintf(stderr,
                         "loom: Renderer::beginFrame: command pool acquire "
                         "failed: %s\n",
                         token.error().message.c_str());
        }
    }
    return true;
}

bool FrameDriver::acquireFrameImage() {
    VkFence wait_fence = VK_NULL_HANDLE;
    if (auto* sync = asVulkanSyncPolicy(*host_.profile.sync)) {
        wait_fence = sync->fenceForSlot(slot);
    }

    VkCommandPool command_pool = VK_NULL_HANDLE;
    frame_command_buffer = VK_NULL_HANDLE;
    if (command_pool_valid[slot]) {
        if (auto* policy =
                asVulkanCommandPoolPolicy(*host_.profile.command_pool)) {
            command_pool = policy->pool(command_pool_tokens[slot]);
            frame_command_buffer =
                policy->commandBuffer(command_pool_tokens[slot]);
        }
    }

    auto image = host_.context->beginFrame(slot, wait_fence, command_pool,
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

void FrameDriver::readPassTimingsIfReady() {
    if (host_.pass_timestamp_pool != VK_NULL_HANDLE &&
        pass_timing_valid[slot]) {
        readPassTimings(slot);
        pass_timing_valid[slot] = false;
    }
}

void FrameDriver::installAsyncSubmitter() {
    host_.graph.setAsyncSubmitter(
        [this](const std::function<void(CommandBuffer&)>& record)
            -> Expected<void, Error> {
            if (host_.context == nullptr || host_.pipeline_cache == nullptr) {
                return Error{Error::Code::VulkanCreationFailed,
                             "Renderer: async submitter is not ready"};
            }
            VkSemaphoreCreateInfo semaphore_info{};
            semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
            VkSemaphore semaphore = VK_NULL_HANDLE;
            if (vkCreateSemaphore(host_.context->device(), &semaphore_info,
                                  nullptr, &semaphore) != VK_SUCCESS) {
                return Error{Error::Code::VulkanCreationFailed,
                             "Renderer: vkCreateSemaphore failed"};
            }
            auto token = host_.context->submitAsync(
                VulkanContext::AsyncQueue::Compute,
                [this, record](VkCommandBuffer command_buffer) {
                    VulkanCommandBuffer wrapper(
                        command_buffer, host_.context->device(),
                        host_.pipeline_cache.get(),
                        host_.context->cmdPushDescriptorSet());
                    record(wrapper);
                },
                {}, semaphore);
            if (!token) {
                vkDestroySemaphore(host_.context->device(), semaphore,
                                   nullptr);
                return token.error();
            }
            async_waits[slot].push_back({semaphore, *token});
            return {};
        });
}

void FrameDriver::addPendingUploadWait(VkSemaphore semaphore,
                                       uint64_t token) {
    pending_upload_waits.push_back({semaphore, token});
}

void FrameDriver::createFrameSync() {
    frame_timeline_value = static_cast<uint64_t>(frame_index) + 1;
    auto sync = host_.profile.sync->createFrameSync(static_cast<uint32_t>(slot));
    if (sync) {
        frame_syncs[slot] = *sync;
        frame_sync_valid[slot] = true;
        frame_timeline_value = frame_syncs[slot].timeline_value;
    } else {
        std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                     sync.error().message.c_str());
    }
}

void FrameDriver::publishFrameState() {
    host_.backend->setFrameImage(image_index);
    ++frame_index;
    in_frame = true;
    frame_begun = true;

    const float elapsed = std::chrono::duration<float>(
                              std::chrono::steady_clock::now() -
                              host_.start_time)
                              .count();
    const VkExtent2D extent = host_.context->extent();
    const float aspect =
        extent.height > 0
            ? static_cast<float>(extent.width) /
                  static_cast<float>(extent.height)
            : 1.0f;
    host_.default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    frame_params =
        Renderer::Impl::makeFrameParams(host_.camera, host_.default_camera,
                                        elapsed);

    const VkCommandBuffer native_command_buffer =
        frame_command_buffer != VK_NULL_HANDLE
            ? frame_command_buffer
            : host_.context->commandBuffer(slot);
    if (!active_command_buffer) {
        active_command_buffer = std::make_unique<VulkanCommandBuffer>(
            native_command_buffer, host_.context->device(),
            host_.pipeline_cache.get(), host_.context->cmdPushDescriptorSet(),
            static_cast<uint32_t>(slot));
    } else {
        active_command_buffer->reset(
            native_command_buffer, host_.context->device(),
            host_.pipeline_cache.get(), host_.context->cmdPushDescriptorSet(),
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
    frame_state.deletion_queue = &host_.resource_manager->deletionQueue();
    host_.resource_manager->setCurrentRetireValue(retire_value);
}

std::span<const RenderItem> FrameDriver::cullVisibleItems() {
    const FrameContext frame =
        ResourceFactory::makeFrameContext(frame_state);

    cull_indices.clear();
    host_.profile.cull->cull(items, frame, frame_params, cull_indices);

    GpuCullResult gpu_cull;
    if (host_.profile.cull->gpuResult(gpu_cull)) {
        host_.graph.setIndirectDraw(gpu_cull.indirect_commands,
                                    gpu_cull.indirect_stride, true);
    } else {
        host_.graph.setIndirectDraw({}, 0, false);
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

bool FrameDriver::ensureItemTransformCapacity(uint32_t count) {
    if (count <= item_transform_capacity && item_transform_token) {
        return true;
    }
    if (host_.context == nullptr) {
        return false;
    }

    const uint32_t capacity = std::max(count, 64u);
    auto created = host_.context->createMappedBuffer(
        static_cast<uint64_t>(capacity) * sizeof(glm::mat4),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!created) {
        return false;
    }

    if (item_transform_token) {
        BufferAllocation previous = item_transform_allocation;
        std::weak_ptr<VulkanContext> weak_context = host_.context;
        host_.resource_manager->deletionQueue().push(
            [weak_context, previous]() mutable {
                if (auto locked = weak_context.lock()) {
                    locked->destroyBuffer(previous);
                }
            });
    }
    item_transform_allocation = *created;
    item_transform_capacity = capacity;
    item_transform_token = std::make_unique<Buffer>("frame.item_transforms");
    item_transform_token->setNativeHandle(
        reinterpret_cast<void*>(item_transform_allocation.buffer));
    item_transform_token->setNativeMemory(
        reinterpret_cast<void*>(item_transform_allocation.memory));
    item_transform_token->setMappedData(item_transform_allocation.mapped);
    item_transform_token->setSizeBytes(item_transform_allocation.size);
    return true;
}

void FrameDriver::prepareItemTransforms(
    std::span<const RenderItem> visible_items) {
    bool needs_item_transforms = false;
    for (const RenderItem& item : visible_items) {
        if (item.material &&
            item.material.get()->itemTransformBinding() >= 0) {
            needs_item_transforms = true;
            break;
        }
    }

    if (!needs_item_transforms) {
        host_.graph.setItemTransforms({});
        return;
    }

    if (!ensureItemTransformCapacity(
            static_cast<uint32_t>(visible_items.size()))) {
        std::fprintf(stderr,
                     "loom: Renderer::endFrame: failed to allocate per-item "
                     "transform buffer\n");
        host_.graph.setItemTransforms({});
        return;
    }

    auto* destination =
        static_cast<glm::mat4*>(item_transform_allocation.mapped);
    for (size_t index = 0; index < visible_items.size(); ++index) {
        destination[index] = visible_items[index].world_transform;
    }

    EscapeHatch escape = active_command_buffer->escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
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
    host_.graph.setItemTransforms(transform_handle);
}

void FrameDriver::recordFrame(std::span<const RenderItem> visible_items) {
    VkCommandBuffer timing_buffer = VK_NULL_HANDLE;
    uint32_t timing_base = 0;
    if (host_.pass_timestamp_pool != VK_NULL_HANDLE) {
        EscapeHatch escape = active_command_buffer->escapeHatch();
        timing_buffer =
            reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    }
    if (timing_buffer != VK_NULL_HANDLE) {
        timing_base = slot * kMaxTimedPasses * 2;
        vkCmdResetQueryPool(timing_buffer, host_.pass_timestamp_pool,
                            timing_base, kMaxTimedPasses * 2);
        pass_timing_names[slot].clear();
        host_.graph.setPassTimingCallback(
            [this, timing_buffer, timing_base](uint32_t pass_index,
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
                        host_.pass_timestamp_pool,
                        timing_base + pass_index * 2);
                } else {
                    vkCmdWriteTimestamp(
                        timing_buffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                        host_.pass_timestamp_pool,
                        timing_base + pass_index * 2 + 1);
                }
            });
    }

    const bool compiled = host_.graph.compile();
    if (compiled) {
        host_.graph.execute(*active_command_buffer, frame_params, visible_items,
                            &host_.resource_manager->deletionQueue());
    }
    frame_failed = !compiled || !host_.graph.lastError().empty();
    if (frame_failed) {
        std::fprintf(stderr,
                     "loom: Renderer::endFrame: graph frame failed: %s\n",
                     host_.graph.lastError().c_str());
    }
    host_.graph.setPassTimingCallback({});
    if (timing_buffer != VK_NULL_HANDLE &&
        !pass_timing_names[slot].empty()) {
        pass_timing_valid[slot] = true;
    }

    if (!host_.context->headless() && !frame_failed) {
        host_.backend->preparePresent(*active_command_buffer, image_index);
    }
}

void FrameDriver::submitFrame() {
    VkSemaphore signal_timeline = VK_NULL_HANDLE;
    uint64_t signal_value = 0;
    if (frame_sync_valid[slot]) {
        signal_timeline = reinterpret_cast<VkSemaphore>(
            frame_syncs[slot].signal_semaphore);
        signal_value = frame_syncs[slot].timeline_value;
    }

    VkFence signal_fence = VK_NULL_HANDLE;
    if (auto* sync = asVulkanSyncPolicy(*host_.profile.sync)) {
        signal_fence = sync->fenceForSlot(slot);
    }

    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    if (command_pool_valid[slot]) {
        if (auto* policy =
                asVulkanCommandPoolPolicy(*host_.profile.command_pool)) {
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
    auto submitted = host_.context->endFrame(
        slot, image_index, signal_timeline, signal_value, signal_fence,
        command_buffer, extra_waits, &frame_submitted, !frame_failed);
    if (frame_submitted) {
        // The GPU submission happened. This is also the case when only
        // presentation failed, so keep the frame sync and mark the command
        // pool as submitted.
        if (frame_sync_valid[slot]) {
            (void)host_.profile.sync->submitAndSignal(frame_syncs[slot]);
        }
        if (command_pool_valid[slot]) {
            host_.profile.command_pool->markSubmitted(command_pool_tokens[slot],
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
            host_.profile.sync->destroyFrameSync(frame_syncs[slot]);
            frame_sync_valid[slot] = false;
        }
    }
    if (!submitted) {
        std::fprintf(stderr, "loom: Renderer::endFrame: %s\n",
                     submitted.error().message.c_str());
    }
    frame_begun = false;
}

void FrameDriver::finalizeFrame() {
    // Only free resources whose frame has actually completed on the GPU.
    // `completed_retire_value` is advanced in prepareFrameSlot() after the
    // reused slot's frame sync has been waited on.
    host_.profile.lifetime->collectGarbage(
        host_.resource_manager->deletionQueue(), completed_retire_value);

    // Drop expired GPU-resource registrations so long-running renderers do not
    // accumulate one weak entry per mesh/material ever created.
    host_.gpu_resources.erase(
        std::remove_if(
            host_.gpu_resources.begin(), host_.gpu_resources.end(),
            [](const std::weak_ptr<GpuResourceLifetime>& resource) {
                return resource.expired();
            }),
        host_.gpu_resources.end());

    if (active_command_buffer) {
        active_command_buffer->reset(VK_NULL_HANDLE, VK_NULL_HANDLE, nullptr,
                                     nullptr, 0);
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

void FrameDriver::readPassTimings(uint32_t frame_slot) {
    if (host_.context == nullptr ||
        host_.pass_timestamp_pool == VK_NULL_HANDLE) {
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
        host_.context->device(), host_.pass_timestamp_pool, base, query_count,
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
            timing.seconds = static_cast<float>(end - begin) *
                             host_.timestamp_period_ns * 1.0e-9f;
        }
        pass_timings.push_back(std::move(timing));
    }
}

void FrameDriver::destroyFrameSyncs() {
    if (!host_.profile.sync) {
        return;
    }
    for (size_t index = 0; index < frame_sync_valid.size(); ++index) {
        if (!frame_sync_valid[index]) {
            continue;
        }
        host_.profile.sync->waitForFrame(frame_syncs[index]);
        host_.profile.sync->destroyFrameSync(frame_syncs[index]);
        frame_sync_valid[index] = false;
    }
}

void FrameDriver::releaseCommandPools() {
    if (!host_.profile.command_pool) {
        return;
    }
    for (size_t index = 0; index < command_pool_valid.size(); ++index) {
        if (command_pool_valid[index]) {
            host_.profile.command_pool->release(command_pool_tokens[index]);
            command_pool_valid[index] = false;
        }
    }
}

}  // namespace loom::detail
