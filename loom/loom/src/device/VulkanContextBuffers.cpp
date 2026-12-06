#include "VulkanContext.h"

#include "VulkanContextHelpers.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace loom::detail {

uint32_t VulkanContext::clampExtent(uint32_t value, uint32_t minimum,
                                    uint32_t maximum) const noexcept {
    return std::clamp(value, minimum, maximum);
}

uint32_t VulkanContext::findMemoryType(
    uint32_t type_bits, VkMemoryPropertyFlags properties) const noexcept {
    if (physical_device_ == VK_NULL_HANDLE) {
        return UINT32_MAX;
    }

    VkPhysicalDeviceMemoryProperties memory_properties{};
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &memory_properties);
    for (uint32_t index = 0; index < memory_properties.memoryTypeCount;
         ++index) {
        if ((type_bits & (1u << index)) != 0 &&
            (memory_properties.memoryTypes[index].propertyFlags & properties) ==
                properties) {
            return index;
        }
    }
    return UINT32_MAX;
}

Expected<BufferAllocation, Error> VulkanContext::createBuffer(
    uint64_t size, VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memory_properties,
    std::span<const uint32_t> concurrent_families) {
    if (device_ == VK_NULL_HANDLE || size == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createBuffer: invalid device or size"};
    }

    BufferAllocation allocation;
    allocation.size = size;

    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = static_cast<VkDeviceSize>(size);
    buffer_info.usage = usage;
    if (concurrent_families.size() > 1) {
        buffer_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        buffer_info.queueFamilyIndexCount =
            static_cast<uint32_t>(concurrent_families.size());
        buffer_info.pQueueFamilyIndices = concurrent_families.data();
    } else {
        buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    if (allocator_ != nullptr && allocator_->supportsGpuAllocation()) {
        AllocationRequest request;
        request.size_bytes = size;
        request.alignment = 1;
        request.usage_flags = static_cast<uint32_t>(usage);
        request.memory_properties = static_cast<uint32_t>(memory_properties);
        request.concurrent_families.assign(concurrent_families.begin(),
                                           concurrent_families.end());
        auto allocated = allocator_->allocate(request);
        if (!allocated) {
            return allocated.error();
        }

        BufferAllocation policy_allocation;
        policy_allocation.size = size;
        policy_allocation.buffer =
            reinterpret_cast<VkBuffer>(allocated->handle);
        policy_allocation.memory =
            reinterpret_cast<VkDeviceMemory>(allocated->memory);
        policy_allocation.mapped = allocated->mapped;
        policy_buffers_[policy_allocation.buffer] = {allocator_, *allocated};
        return policy_allocation;
    }

#if defined(LOOM_VMA_FOUND)
    if (vma_allocator_ != VK_NULL_HANDLE) {
        VmaAllocationCreateInfo vma_info{};
        const bool host_visible =
            (memory_properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
        if (host_visible) {
            vma_info.usage = VMA_MEMORY_USAGE_AUTO;
            vma_info.flags =
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
            vma_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
            if ((memory_properties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) !=
                0) {
                vma_info.requiredFlags |=
                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            }
        } else {
            vma_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            vma_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        }

        VmaAllocationInfo allocation_info{};
        const VkResult vma_result = vmaCreateBuffer(
            vma_allocator_, &buffer_info, &vma_info, &allocation.buffer,
            &allocation.vma_allocation, &allocation_info);
        if (vma_result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vmaCreateBuffer", vma_result);
        }
        allocation.memory = allocation_info.deviceMemory;
        allocation.mapped = allocation_info.pMappedData;
        return allocation;
    }
#endif

    VkResult result =
        vkCreateBuffer(device_, &buffer_info, nullptr, &allocation.buffer);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateBuffer", result);
    }

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, allocation.buffer, &requirements);
    const uint32_t memory_type =
        findMemoryType(requirements.memoryTypeBits, memory_properties);
    if (memory_type == UINT32_MAX) {
        destroyBuffer(allocation);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createBuffer: no suitable memory type"};
    }

    VkMemoryAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate_info.allocationSize = requirements.size;
    allocate_info.memoryTypeIndex = memory_type;
    result = vkAllocateMemory(device_, &allocate_info, nullptr,
                              &allocation.memory);
    if (result != VK_SUCCESS) {
        destroyBuffer(allocation);
        return VulkanContextHelpers::vulkanError("vkAllocateMemory", result);
    }

    result = vkBindBufferMemory(device_, allocation.buffer, allocation.memory,
                                0);
    if (result != VK_SUCCESS) {
        destroyBuffer(allocation);
        return VulkanContextHelpers::vulkanError("vkBindBufferMemory", result);
    }
    return allocation;
}

bool VulkanContext::ensureStagingScratch(uint64_t size) {
    if (staging_scratch_.buffer != VK_NULL_HANDLE &&
        staging_scratch_.size >= size && staging_scratch_.mapped != nullptr) {
        return true;
    }
    auto created = createBuffer(
        size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (!created) {
        return false;
    }
    void* mapped = created->mapped;
#if !defined(LOOM_VMA_FOUND)
    if (vkMapMemory(device_, created->memory, 0, created->size, 0, &mapped) !=
        VK_SUCCESS) {
        destroyBuffer(*created);
        return false;
    }
#endif
    if (mapped == nullptr) {
        destroyBuffer(*created);
        return false;
    }
    if (staging_scratch_.buffer != VK_NULL_HANDLE) {
        destroyBuffer(staging_scratch_);
    }
    staging_scratch_ = *created;
    staging_scratch_.mapped = mapped;
    return true;
}

bool VulkanContext::stageAsyncData(std::span<const std::byte> data,
                                   uint32_t layers, uint64_t layer_size,
                                   uint64_t layer_stride,
                                   VkBuffer& buffer, uint64_t& offset) {
    if (data.empty() || layers == 0 || layer_size == 0 ||
        layer_stride < layer_size) {
        return false;
    }
    std::lock_guard<std::mutex> lock(async_staging_mutex_);
    const uint64_t alignment =
        async_staging_alignment_ == 0 ? 4 : async_staging_alignment_;
    const auto align_up = [alignment](uint64_t value) {
        return (value + alignment - 1) / alignment * alignment;
    };
    const uint64_t needed = align_up(layer_stride * layers);

    if (async_staging_.buffer == VK_NULL_HANDLE ||
        needed > async_staging_capacity_) {
        // Grow (or create) the ring; wait for idle so no in-flight transfer
        // references the old buffer.
        (void)waitIdle();
        if (async_staging_.buffer != VK_NULL_HANDLE) {
            destroyBuffer(async_staging_);
            async_staging_ = {};
        }
        uint64_t capacity = 8ull * 1024 * 1024;
        while (capacity < needed) {
            capacity *= 2;
        }
        auto created = createBuffer(capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (!created) {
            return false;
        }
        void* mapped_ptr = created->mapped;
#if !defined(LOOM_VMA_FOUND)
        if (vkMapMemory(device_, created->memory, 0, created->size, 0,
                        &mapped_ptr) != VK_SUCCESS) {
            destroyBuffer(*created);
            return false;
        }
#endif
        if (mapped_ptr == nullptr) {
            destroyBuffer(*created);
            return false;
        }
        async_staging_ = *created;
        async_staging_.mapped = mapped_ptr;
        async_staging_capacity_ = capacity;
        async_staging_offset_ = 0;
    }

    uint64_t range_offset = align_up(async_staging_offset_);
    if (range_offset + needed > async_staging_capacity_) {
        // Wrap: ensure all in-flight transfers finished before reusing memory.
        (void)waitIdle();
        range_offset = 0;
    }

    auto* base = static_cast<std::byte*>(async_staging_.mapped) + range_offset;
    for (uint32_t layer = 0; layer < layers; ++layer) {
        std::memcpy(
            base + static_cast<uint64_t>(layer) * layer_stride,
            data.data() + static_cast<uint64_t>(layer) * layer_size,
            static_cast<size_t>(layer_size));
    }
    buffer = async_staging_.buffer;
    offset = range_offset;
    async_staging_offset_ = range_offset + needed;
    return true;
}

Expected<BufferAllocation, Error> VulkanContext::uploadBuffer(
    std::span<const std::byte> data, VkBufferUsageFlags usage) {
    if (data.empty()) {
        return BufferAllocation{};
    }
    if (device_ == VK_NULL_HANDLE || upload_pool_ == VK_NULL_HANDLE ||
        upload_fence_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::uploadBuffer: upload resources are not "
                     "ready"};
    }

    // Reuse a persistent host-visible staging buffer instead of allocating one
    // per upload. The blocking wait below makes the buffer reusable
    // immediately, so the lock only serializes concurrent synchronous uploads.
    std::lock_guard<std::mutex> staging_lock(staging_mutex_);
    if (!ensureStagingScratch(data.size())) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::uploadBuffer: staging buffer is not "
                     "ready"};
    }
    std::memcpy(staging_scratch_.mapped, data.data(), data.size());
    const VkBuffer staging_buffer = staging_scratch_.buffer;

    auto destination = createBuffer(
        data.size(), usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (!destination) {
        return destination.error();
    }

    VkResult result = vkResetCommandPool(device_, upload_pool_, 0);
    if (result != VK_SUCCESS) {
        destroyBuffer(*destination);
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
        destroyBuffer(*destination);
        return VulkanContextHelpers::vulkanError("vkAllocateCommandBuffers", result);
    }

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(command_buffer, &begin_info);

    if (result == VK_SUCCESS) {
        VkBufferCopy copy{};
        copy.srcOffset = 0;
        copy.dstOffset = 0;
        copy.size = static_cast<VkDeviceSize>(data.size());
        vkCmdCopyBuffer(command_buffer, staging_buffer, destination->buffer, 1,
                        &copy);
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
        result = vkQueueSubmit(graphics_queue_, 1, &submit_info,
                               upload_fence_);
    }

    if (result == VK_SUCCESS) {
        result = vkWaitForFences(device_, 1, &upload_fence_, VK_TRUE,
                                 std::numeric_limits<uint64_t>::max());
    }

    vkFreeCommandBuffers(device_, upload_pool_, 1, &command_buffer);

    if (result != VK_SUCCESS) {
        destroyBuffer(*destination);
        return VulkanContextHelpers::vulkanError("VulkanContext::uploadBuffer", result);
    }
    return destination;
}

Expected<BufferAllocation, Error> VulkanContext::createMappedBuffer(
    uint64_t size, VkBufferUsageFlags usage) {
    auto allocation = createBuffer(
        size, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (!allocation) {
        return allocation.error();
    }

#if defined(LOOM_VMA_FOUND)
    if (allocation->mapped == nullptr) {
        destroyBuffer(*allocation);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createMappedBuffer: allocation is not "
                     "mapped"};
    }
    return allocation;
#else
    void* mapped = nullptr;
    const VkResult result = vkMapMemory(device_, allocation->memory, 0,
                                        allocation->size, 0, &mapped);
    if (result != VK_SUCCESS) {
        destroyBuffer(*allocation);
        return VulkanContextHelpers::vulkanError("vkMapMemory", result);
    }
    allocation->mapped = mapped;
    return allocation;
#endif
}

void VulkanContext::destroyBuffer(BufferAllocation& allocation) noexcept {
    auto policy_allocation = policy_buffers_.find(allocation.buffer);
    if (policy_allocation != policy_buffers_.end()) {
        if (policy_allocation->second.policy != nullptr) {
            policy_allocation->second.policy->free(
                policy_allocation->second.allocation);
        }
        policy_buffers_.erase(policy_allocation);
        allocation = {};
        return;
    }

#if defined(LOOM_VMA_FOUND)
    if (allocation.vma_allocation != VK_NULL_HANDLE &&
        vma_allocator_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(vma_allocator_, allocation.buffer,
                         allocation.vma_allocation);
        allocation = {};
        return;
    }
#endif
    if (device_ != VK_NULL_HANDLE) {
        if (allocation.mapped != nullptr && allocation.memory != VK_NULL_HANDLE) {
            vkUnmapMemory(device_, allocation.memory);
        }
        if (allocation.buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, allocation.buffer, nullptr);
        }
        if (allocation.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, allocation.memory, nullptr);
        }
    }
    allocation = {};
}

}  // namespace loom::detail
