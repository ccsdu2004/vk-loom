#include "VulkanContext.h"

#include "VulkanBarriers.h"
#include "VulkanContextHelpers.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

namespace loom::detail {

Expected<ImageAllocation, Error> VulkanContext::createImage(
    uint32_t width, uint32_t height, uint32_t depth, uint32_t mip_levels,
    uint32_t array_layers, VkFormat format, VkImageUsageFlags usage,
    std::span<const uint32_t> concurrent_families,
    VkSampleCountFlagBits samples) {
    if (device_ == VK_NULL_HANDLE || width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createImage: invalid device or extent"};
    }

    if (allocator_ != nullptr && allocator_->supportsGpuAllocation()) {
        AllocationRequest request;
        request.kind = AllocationKind::Image;
        request.image.width = width;
        request.image.height = height;
        request.image.depth = depth == 0 ? 1 : depth;
        request.image.mip_levels = mip_levels == 0 ? 1 : mip_levels;
        request.image.array_layers = array_layers == 0 ? 1 : array_layers;
        request.image.samples = static_cast<uint32_t>(samples);
        request.image.format = static_cast<uint32_t>(format);
        request.image.usage = static_cast<uint32_t>(usage);
        request.image.concurrent_families.assign(concurrent_families.begin(),
                                                 concurrent_families.end());

        auto allocated = allocator_->allocate(request);
        if (!allocated) {
            return allocated.error();
        }

        ImageAllocation image_allocation;
        image_allocation.image =
            reinterpret_cast<VkImage>(allocated->handle);
        image_allocation.memory =
            reinterpret_cast<VkDeviceMemory>(allocated->memory);
        policy_images_[image_allocation.image] = {allocator_, *allocated};
        return image_allocation;
    }

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent = {width, height, depth == 0 ? 1 : depth};
    image_info.mipLevels = mip_levels == 0 ? 1 : mip_levels;
    image_info.arrayLayers = array_layers == 0 ? 1 : array_layers;
    image_info.format = format;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = usage;
    image_info.samples = samples;
    if (concurrent_families.size() > 1) {
        image_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        image_info.queueFamilyIndexCount =
            static_cast<uint32_t>(concurrent_families.size());
        image_info.pQueueFamilyIndices = concurrent_families.data();
    } else {
        image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    ImageAllocation allocation;
#if defined(LOOM_VMA_FOUND)
    if (vma_allocator_ != VK_NULL_HANDLE) {
        VmaAllocationCreateInfo vma_info{};
        vma_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vma_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        VmaAllocationInfo result_info{};
        const VkResult vma_result = vmaCreateImage(
            vma_allocator_, &image_info, &vma_info, &allocation.image,
            &allocation.vma_allocation, &result_info);
        if (vma_result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vmaCreateImage", vma_result);
        }
        allocation.memory = result_info.deviceMemory;
        return allocation;
    }
#endif

    VkResult result =
        vkCreateImage(device_, &image_info, nullptr, &allocation.image);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateImage", result);
    }

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device_, allocation.image, &requirements);
    const uint32_t memory_type =
        findMemoryType(requirements.memoryTypeBits,
                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memory_type == UINT32_MAX) {
        destroyImage(allocation);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createImage: no suitable memory type"};
    }

    VkMemoryAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate_info.allocationSize = requirements.size;
    allocate_info.memoryTypeIndex = memory_type;
    result = vkAllocateMemory(device_, &allocate_info, nullptr,
                              &allocation.memory);
    if (result != VK_SUCCESS) {
        destroyImage(allocation);
        return VulkanContextHelpers::vulkanError("vkAllocateMemory", result);
    }
    result = vkBindImageMemory(device_, allocation.image, allocation.memory, 0);
    if (result != VK_SUCCESS) {
        destroyImage(allocation);
        return VulkanContextHelpers::vulkanError("vkBindImageMemory", result);
    }
    return allocation;
}

void VulkanContext::destroyImage(ImageAllocation& allocation) noexcept {
    auto policy_allocation = policy_images_.find(allocation.image);
    if (policy_allocation != policy_images_.end()) {
        if (policy_allocation->second.policy != nullptr) {
            policy_allocation->second.policy->free(
                policy_allocation->second.allocation);
        }
        policy_images_.erase(policy_allocation);
        allocation = {};
        return;
    }

#if defined(LOOM_VMA_FOUND)
    if (allocation.vma_allocation != VK_NULL_HANDLE &&
        vma_allocator_ != VK_NULL_HANDLE) {
        vmaDestroyImage(vma_allocator_, allocation.image,
                        allocation.vma_allocation);
        allocation = {};
        return;
    }
#endif
    if (device_ != VK_NULL_HANDLE) {
        if (allocation.image != VK_NULL_HANDLE) {
            vkDestroyImage(device_, allocation.image, nullptr);
        }
        if (allocation.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, allocation.memory, nullptr);
        }
    }
    allocation = {};
}

Expected<void, Error> VulkanContext::uploadImage(
    ImageAllocation& image, uint32_t width, uint32_t height,
    std::span<const std::byte> pixels, uint32_t array_layers,
    uint32_t mip_levels) {
    const uint32_t layers = array_layers == 0 ? 1 : array_layers;
    const uint32_t levels = mip_levels == 0 ? 1 : mip_levels;
    if (device_ == VK_NULL_HANDLE || upload_pool_ == VK_NULL_HANDLE ||
        upload_fence_ == VK_NULL_HANDLE || image.image == VK_NULL_HANDLE ||
        width == 0 || height == 0 || pixels.empty()) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "VulkanContext::uploadImage: invalid upload request"};
    }
    const uint64_t texels =
        static_cast<uint64_t>(width) * height * layers;
    if (pixels.size() % texels != 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "VulkanContext::uploadImage: pixel data does not match "
                     "the extent and layer count"};
    }
    const uint64_t bytes_per_pixel = pixels.size() / texels;
    const uint64_t layer_size = static_cast<uint64_t>(width) * height *
                                bytes_per_pixel;

    auto staging = createMappedBuffer(pixels.size(),
                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    if (!staging) {
        return staging.error();
    }
    std::memcpy(staging->mapped, pixels.data(), pixels.size());

    VkResult result = vkResetCommandPool(device_, upload_pool_, 0);
    if (result != VK_SUCCESS) {
        destroyBuffer(*staging);
        return VulkanContextHelpers::vulkanError("vkResetCommandPool", result);
    }

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.commandPool = upload_pool_;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_info.commandBufferCount = 1;

    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(device_, &allocate_info, &command_buffer);
    if (result != VK_SUCCESS) {
        destroyBuffer(*staging);
        return VulkanContextHelpers::vulkanError("vkAllocateCommandBuffers", result);
    }

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(command_buffer, &begin_info);

    if (result == VK_SUCCESS) {
        recordImageUpload(command_buffer, image, staging->buffer, 0,
                          layer_size, width, height, layers, levels);
        result = vkEndCommandBuffer(command_buffer);
    }

    if (result == VK_SUCCESS) {
        result = vkResetFences(device_, 1, &upload_fence_);
    }
    if (result == VK_SUCCESS) {
        VkSubmitInfo submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &command_buffer;
        result = vkQueueSubmit(graphics_queue_, 1, &submit_info, upload_fence_);
    }
    if (result == VK_SUCCESS) {
        result = vkWaitForFences(
            device_, 1, &upload_fence_, VK_TRUE,
            std::numeric_limits<uint64_t>::max());
    }

    vkFreeCommandBuffers(device_, upload_pool_, 1, &command_buffer);
    destroyBuffer(*staging);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("VulkanContext::uploadImage", result);
    }
    return {};
}

void VulkanContext::recordImageUpload(VkCommandBuffer command_buffer,
                                      const ImageAllocation& image,
                                      VkBuffer staging, uint64_t buffer_offset,
                                      uint64_t layer_stride, uint32_t width,
                                      uint32_t height, uint32_t layers,
                                      uint32_t levels) {
    VkImageMemoryBarrier barrier = imageMemoryBarrier(
        image.image, VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0,
        layers);
    vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);

    std::vector<VkBufferImageCopy> regions;
    regions.reserve(layers);
    for (uint32_t layer = 0; layer < layers; ++layer) {
        VkBufferImageCopy region{};
        region.bufferOffset = buffer_offset + layer * layer_stride;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = layer;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = {width, height, 1};
        regions.push_back(region);
    }
    vkCmdCopyBufferToImage(command_buffer, staging, image.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           static_cast<uint32_t>(regions.size()),
                           regions.data());

    for (uint32_t level = 1; level < levels; ++level) {
        VkImageMemoryBarrier source_barrier = barrier;
        source_barrier.subresourceRange.baseMipLevel = level - 1;
        source_barrier.subresourceRange.levelCount = 1;
        source_barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        source_barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        source_barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        source_barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                             nullptr, 1, &source_barrier);

        VkImageBlit blit{};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.mipLevel = level - 1;
        blit.srcSubresource.baseArrayLayer = 0;
        blit.srcSubresource.layerCount = layers;
        blit.srcOffsets[1] = {
            static_cast<int32_t>(std::max(1u, width >> (level - 1))),
            static_cast<int32_t>(std::max(1u, height >> (level - 1))), 1};
        blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.dstSubresource.mipLevel = level;
        blit.dstSubresource.baseArrayLayer = 0;
        blit.dstSubresource.layerCount = layers;
        blit.dstOffsets[1] = {
            static_cast<int32_t>(std::max(1u, width >> level)),
            static_cast<int32_t>(std::max(1u, height >> level)), 1};
        vkCmdBlitImage(command_buffer, image.image,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       VK_FILTER_LINEAR);
    }

    if (levels > 1) {
        VkImageMemoryBarrier read_barrier = barrier;
        read_barrier.subresourceRange.baseMipLevel = 0;
        read_barrier.subresourceRange.levelCount = levels - 1;
        read_barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        read_barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        read_barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        read_barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
        vkCmdPipelineBarrier(
            command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
            1, &read_barrier);
    }

    VkImageMemoryBarrier last_barrier = barrier;
    last_barrier.subresourceRange.baseMipLevel = levels - 1;
    last_barrier.subresourceRange.levelCount = 1;
    last_barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    last_barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    last_barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    last_barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
    vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr,
                         0, nullptr, 1, &last_barrier);
}

Expected<uint64_t, Error> VulkanContext::uploadImageAsync(
    ImageAllocation& image, uint32_t width, uint32_t height,
    std::span<const std::byte> pixels, uint32_t array_layers,
    uint32_t mip_levels, VkSemaphore signal_semaphore) {
    const uint32_t layers = array_layers == 0 ? 1 : array_layers;
    const uint32_t levels = mip_levels == 0 ? 1 : mip_levels;
    if (device_ == VK_NULL_HANDLE || image.image == VK_NULL_HANDLE ||
        width == 0 || height == 0 || pixels.empty()) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "VulkanContext::uploadImageAsync: invalid upload request"};
    }
    const uint64_t texels =
        static_cast<uint64_t>(width) * height * layers;
    if (pixels.size() % texels != 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "VulkanContext::uploadImageAsync: pixel data does not "
                     "match the extent and layer count"};
    }
    const uint64_t layer_size =
        static_cast<uint64_t>(width) * height * (pixels.size() / texels);

    // Pack layers with the device's optimal buffer-copy offset alignment so
    // each per-layer bufferOffset is valid.
    const uint64_t alignment =
        async_staging_alignment_ == 0 ? 4 : async_staging_alignment_;
    const uint64_t layer_stride =
        (layer_size + alignment - 1) / alignment * alignment;
    const uint64_t total = layer_stride * layers;

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    uint64_t staging_offset = 0;
    void* staging_mapped = nullptr;
    if (!allocAsyncStaging(total, staging_buffer, staging_offset,
                           staging_mapped)) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::uploadImageAsync: async staging "
                     "allocation failed"};
    }
    for (uint32_t layer = 0; layer < layers; ++layer) {
        std::memcpy(
            static_cast<std::byte*>(staging_mapped) + layer * layer_stride,
            pixels.data() + layer * layer_size, layer_size);
    }

    const ImageAllocation target = image;
    auto token = submitAsync(
        AsyncQueue::Transfer,
        [this, target, staging_buffer, staging_offset, layer_stride, width,
         height, layers, levels](VkCommandBuffer command_buffer) {
            recordImageUpload(command_buffer, target, staging_buffer,
                              staging_offset, layer_stride, width, height,
                              layers, levels);
        },
        {}, signal_semaphore);
    if (!token) {
        return token.error();
    }
    return token;
}

Expected<void, Error> VulkanContext::immediateSubmit(
    const std::function<void(VkCommandBuffer)>& record) {
    if (device_ == VK_NULL_HANDLE || upload_pool_ == VK_NULL_HANDLE ||
        upload_fence_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::immediateSubmit: upload resources are "
                     "not ready"};
    }

    VkResult result = vkResetCommandPool(device_, upload_pool_, 0);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkResetCommandPool", result);
    }

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.commandPool = upload_pool_;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_info.commandBufferCount = 1;

    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(device_, &allocate_info, &command_buffer);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkAllocateCommandBuffers", result);
    }

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(command_buffer, &begin_info);
    if (result == VK_SUCCESS) {
        record(command_buffer);
        result = vkEndCommandBuffer(command_buffer);
    }

    if (result == VK_SUCCESS) {
        result = vkResetFences(device_, 1, &upload_fence_);
    }
    if (result == VK_SUCCESS) {
        VkSubmitInfo submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &command_buffer;
        result = vkQueueSubmit(graphics_queue_, 1, &submit_info, upload_fence_);
    }
    if (result == VK_SUCCESS) {
        result = vkWaitForFences(
            device_, 1, &upload_fence_, VK_TRUE,
            std::numeric_limits<uint64_t>::max());
    }

    vkFreeCommandBuffers(device_, upload_pool_, 1, &command_buffer);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("VulkanContext::immediateSubmit", result);
    }
    return {};
}

Expected<uint64_t, Error> VulkanContext::submitAsync(
    AsyncQueue queue_kind, const std::function<void(VkCommandBuffer)>& record,
    std::vector<BufferAllocation> retained,
    VkSemaphore signal_semaphore) {
    if (device_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::submitAsync: device is not ready"};
    }

    VkQueue queue = queue_kind == AsyncQueue::Transfer ? transfer_queue_
                                                       : compute_queue_;
    VkCommandPool pool = queue_kind == AsyncQueue::Transfer
                             ? async_transfer_pool_
                             : async_compute_pool_;
    if (queue == VK_NULL_HANDLE || pool == VK_NULL_HANDLE) {
        // A command pool must belong to the queue family it is submitted to.
        queue = graphics_queue_;
        pool = upload_pool_;
    }
    if (queue == VK_NULL_HANDLE || pool == VK_NULL_HANDLE) {
        for (BufferAllocation& buffer : retained) {
            destroyBuffer(buffer);
        }
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::submitAsync: no queue or command pool"};
    }

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    VkResult result = vkCreateFence(device_, &fence_info, nullptr, &fence);
    if (result != VK_SUCCESS) {
        for (BufferAllocation& buffer : retained) {
            destroyBuffer(buffer);
        }
        return VulkanContextHelpers::vulkanError("vkCreateFence", result);
    }

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.commandPool = pool;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_info.commandBufferCount = 1;
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(device_, &allocate_info, &command_buffer);
    if (result == VK_SUCCESS) {
        VkCommandBufferBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        result = vkBeginCommandBuffer(command_buffer, &begin_info);
    }
    if (result == VK_SUCCESS) {
        record(command_buffer);
        result = vkEndCommandBuffer(command_buffer);
    }
    if (result == VK_SUCCESS) {
        VkSubmitInfo submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &command_buffer;
        if (signal_semaphore != VK_NULL_HANDLE) {
            submit_info.signalSemaphoreCount = 1;
            submit_info.pSignalSemaphores = &signal_semaphore;
        }
        result = vkQueueSubmit(queue, 1, &submit_info, fence);
    }
    if (result != VK_SUCCESS) {
        if (command_buffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device_, pool, 1, &command_buffer);
        }
        vkDestroyFence(device_, fence, nullptr);
        for (BufferAllocation& buffer : retained) {
            destroyBuffer(buffer);
        }
        return VulkanContextHelpers::vulkanError("VulkanContext::submitAsync", result);
    }

    AsyncJob job;
    job.id = next_async_id_++;
    job.pool = pool;
    job.command_buffer = command_buffer;
    job.fence = fence;
    job.retained = std::move(retained);
    async_jobs_.push_back(std::move(job));
    return async_jobs_.back().id;
}

Expected<void, Error> VulkanContext::waitAsync(uint64_t token) {
    for (auto it = async_jobs_.begin(); it != async_jobs_.end(); ++it) {
        if (it->id != token) {
            continue;
        }
        const VkResult result = vkWaitForFences(
            device_, 1, &it->fence, VK_TRUE,
            std::numeric_limits<uint64_t>::max());
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkWaitForFences", result);
        }
        vkDestroyFence(device_, it->fence, nullptr);
        vkFreeCommandBuffers(device_, it->pool, 1, &it->command_buffer);
        for (BufferAllocation& buffer : it->retained) {
            destroyBuffer(buffer);
        }
        async_jobs_.erase(it);
        return {};
    }
    return Error{Error::Code::InvalidLifetimeToken,
                 "VulkanContext::waitAsync: unknown token"};
}

void VulkanContext::pollAsync() {
    for (auto it = async_jobs_.begin(); it != async_jobs_.end();) {
        const VkResult status = vkGetFenceStatus(device_, it->fence);
        if (status != VK_SUCCESS) {
            ++it;
            continue;
        }
        vkDestroyFence(device_, it->fence, nullptr);
        vkFreeCommandBuffers(device_, it->pool, 1, &it->command_buffer);
        for (BufferAllocation& buffer : it->retained) {
            destroyBuffer(buffer);
        }
        it = async_jobs_.erase(it);
    }
}

Expected<void, Error> VulkanContext::waitIdle() {
    if (device_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::waitIdle: device is not ready"};
    }
    const VkResult result = vkDeviceWaitIdle(device_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkDeviceWaitIdle", result);
    }
    return {};
}

}  // namespace loom::detail
