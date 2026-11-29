#include <loom/policy/AllocatorPolicy.h>

#include "AllocatorPoliciesInternal.h"

#include "device/VulkanContext.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <memory>

#if defined(_MSC_VER)
#include <malloc.h>
#endif

namespace loom {
namespace {

bool isPowerOfTwo(uint64_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

void* allocateAligned(uint64_t size_bytes, uint64_t alignment) {
#if defined(_MSC_VER)
    return _aligned_malloc(static_cast<size_t>(size_bytes),
                           static_cast<size_t>(alignment));
#else
    return std::aligned_alloc(static_cast<size_t>(alignment),
                              static_cast<size_t>(size_bytes));
#endif
}

void freeAligned(void* pointer) noexcept {
#if defined(_MSC_VER)
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}

class HeapAllocatorPolicy : public AllocatorPolicy {
public:
    HeapAllocatorPolicy(const char* name, bool supports_external_memory,
                        bool available = true) noexcept
        : name_(name),
          supports_external_memory_(supports_external_memory),
          available_(available) {}

    const char* name() const noexcept override;
    bool isAvailable() const noexcept override;
    Expected<Allocation, Error> allocate(
        const AllocationRequest& request) override;
    void free(Allocation& allocation) noexcept override;
    bool supportsExternalMemory() const noexcept override;

private:
    const char* name_;
    bool        supports_external_memory_;
    bool        available_ = true;
};

const char* HeapAllocatorPolicy::name() const noexcept {
    return name_;
}

bool HeapAllocatorPolicy::isAvailable() const noexcept {
    return available_;
}

Expected<Allocation, Error> HeapAllocatorPolicy::allocate(
    const AllocationRequest& request) {
    if (request.size_bytes == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "AllocatorPolicy::allocate: size_bytes must be non-zero"};
    }

    const uint64_t alignment = request.alignment == 0 ? 1 : request.alignment;
    if (!isPowerOfTwo(alignment)) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "AllocatorPolicy::allocate: alignment must be a power of "
                     "two"};
    }

    const uint64_t effective_alignment =
        std::max<uint64_t>(alignment, sizeof(void*));
    const uint64_t padding = effective_alignment - 1;
    if (request.size_bytes > UINT64_MAX - padding) {
        return Error{Error::Code::OutOfMemory,
                     "AllocatorPolicy::allocate: size overflow"};
    }
    const uint64_t rounded_size =
        (request.size_bytes + padding) & ~padding;

    void* memory = allocateAligned(rounded_size, effective_alignment);
    if (memory == nullptr) {
        return Error{Error::Code::OutOfMemory,
                     "AllocatorPolicy::allocate: aligned allocation failed"};
    }

    Allocation allocation;
    allocation.handle = memory;
    allocation.mapped = memory;
    allocation.size_bytes = request.size_bytes;
    allocation.alignment = alignment;
    return allocation;
}

void HeapAllocatorPolicy::free(Allocation& allocation) noexcept {
    if (allocation.handle != nullptr) {
        freeAligned(allocation.handle);
    }
    allocation = {};
}

bool HeapAllocatorPolicy::supportsExternalMemory() const noexcept {
    return supports_external_memory_;
}

#if defined(LOOM_VMA_FOUND)
class VmaAllocatorPolicy final : public HeapAllocatorPolicy,
                                 public detail::VulkanAllocatorBinding {
public:
    VmaAllocatorPolicy() noexcept
        : HeapAllocatorPolicy("VmaAllocatorPolicy", false, true) {}

    bool supportsGpuAllocation() const noexcept override {
        return vma_allocator_ != VK_NULL_HANDLE;
    }

    Expected<Allocation, Error> allocate(
        const AllocationRequest& request) override;
    void free(Allocation& allocation) noexcept override;

    void attachVma(VkDevice device, VmaAllocator allocator) override {
        device_ = device;
        vma_allocator_ = allocator;
    }

    void detachVma() override {
        device_ = VK_NULL_HANDLE;
        vma_allocator_ = VK_NULL_HANDLE;
    }

private:
    VkDevice      device_ = VK_NULL_HANDLE;
    VmaAllocator  vma_allocator_ = VK_NULL_HANDLE;
};

Expected<Allocation, Error> VmaAllocatorPolicy::allocate(
    const AllocationRequest& request) {
    if (vma_allocator_ == VK_NULL_HANDLE) {
        return HeapAllocatorPolicy::allocate(request);
    }
    if (request.kind == AllocationKind::Image) {
        const ImageAllocationDesc& image = request.image;
        if (image.width == 0 || image.height == 0 || image.format == 0 ||
            image.usage == 0) {
            return Error{Error::Code::InvalidAllocationRequest,
                         "AllocatorPolicy::allocate: invalid image request"};
        }

        VkImageCreateInfo image_info{};
        image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        image_info.imageType = VK_IMAGE_TYPE_2D;
        image_info.extent = {image.width, image.height,
                             image.depth == 0 ? 1u : image.depth};
        image_info.mipLevels = image.mip_levels == 0 ? 1u : image.mip_levels;
        image_info.arrayLayers =
            image.array_layers == 0 ? 1u : image.array_layers;
        image_info.format = static_cast<VkFormat>(image.format);
        image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
        image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        image_info.usage = static_cast<VkImageUsageFlags>(image.usage);
        image_info.samples = static_cast<VkSampleCountFlagBits>(
            image.samples == 0 ? 1 : image.samples);
        if (image.concurrent_families.size() > 1) {
            image_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
            image_info.queueFamilyIndexCount =
                static_cast<uint32_t>(image.concurrent_families.size());
            image_info.pQueueFamilyIndices =
                image.concurrent_families.data();
        } else {
            image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }

        VmaAllocationCreateInfo allocation_info{};
        allocation_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        allocation_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

        VkImage vk_image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VmaAllocationInfo result_info{};
        const VkResult result =
            vmaCreateImage(vma_allocator_, &image_info, &allocation_info,
                           &vk_image, &allocation, &result_info);
        if (result != VK_SUCCESS) {
            const Error::Code code =
                result == VK_ERROR_OUT_OF_DEVICE_MEMORY ||
                        result == VK_ERROR_OUT_OF_HOST_MEMORY
                    ? Error::Code::OutOfMemory
                    : Error::Code::VulkanCreationFailed;
            return Error{code,
                         "AllocatorPolicy::allocate: vmaCreateImage failed"};
        }

        Allocation output;
        output.kind = AllocationKind::Image;
        output.handle = reinterpret_cast<void*>(vk_image);
        output.memory = reinterpret_cast<void*>(result_info.deviceMemory);
        output.allocation = reinterpret_cast<void*>(allocation);
        output.size_bytes = 0;
        output.alignment = 1;
        return output;
    }

    if (request.size_bytes == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "AllocatorPolicy::allocate: size_bytes must be non-zero"};
    }

    const uint64_t alignment = request.alignment == 0 ? 1 : request.alignment;
    if (!isPowerOfTwo(alignment)) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "AllocatorPolicy::allocate: alignment must be a power of "
                     "two"};
    }

    constexpr VkBufferUsageFlags kDefaultUsage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
        VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const VkBufferUsageFlags usage = request.usage_flags == 0
                                         ? kDefaultUsage
                                         : static_cast<VkBufferUsageFlags>(
                                               request.usage_flags);

    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = static_cast<VkDeviceSize>(request.size_bytes);
    buffer_info.usage = usage;
    if (request.concurrent_families.size() > 1) {
        buffer_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        buffer_info.queueFamilyIndexCount =
            static_cast<uint32_t>(request.concurrent_families.size());
        buffer_info.pQueueFamilyIndices =
            request.concurrent_families.data();
    } else {
        buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    VmaAllocationCreateInfo allocation_info{};
    const bool host_visible =
        (request.memory_properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
    if (host_visible) {
        allocation_info.usage = VMA_MEMORY_USAGE_AUTO;
        allocation_info.flags =
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
            VMA_ALLOCATION_CREATE_MAPPED_BIT;
        allocation_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        if ((request.memory_properties &
             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0) {
            allocation_info.requiredFlags |=
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        }
    } else {
        allocation_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        allocation_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    }

    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo result_info{};
    const VkResult result =
        vmaCreateBuffer(vma_allocator_, &buffer_info, &allocation_info,
                        &buffer, &allocation, &result_info);
    if (result != VK_SUCCESS) {
        const Error::Code code =
            result == VK_ERROR_OUT_OF_DEVICE_MEMORY ||
                    result == VK_ERROR_OUT_OF_HOST_MEMORY
                ? Error::Code::OutOfMemory
                : Error::Code::VulkanCreationFailed;
        return Error{code,
                     "AllocatorPolicy::allocate: vmaCreateBuffer failed"};
    }

    Allocation output;
    output.kind = AllocationKind::Buffer;
    output.handle = reinterpret_cast<void*>(buffer);
    output.memory = reinterpret_cast<void*>(result_info.deviceMemory);
    output.allocation = reinterpret_cast<void*>(allocation);
    output.mapped = result_info.pMappedData;
    output.size_bytes = request.size_bytes;
    output.alignment = alignment;
    return output;
}

void VmaAllocatorPolicy::free(Allocation& allocation) noexcept {
    if (allocation.allocation != nullptr &&
        vma_allocator_ != VK_NULL_HANDLE) {
        if (allocation.kind == AllocationKind::Image) {
            vmaDestroyImage(
                vma_allocator_,
                reinterpret_cast<VkImage>(allocation.handle),
                reinterpret_cast<VmaAllocation>(allocation.allocation));
        } else {
            vmaDestroyBuffer(
                vma_allocator_,
                reinterpret_cast<VkBuffer>(allocation.handle),
                reinterpret_cast<VmaAllocation>(allocation.allocation));
        }
        allocation = {};
        return;
    }
    HeapAllocatorPolicy::free(allocation);
}
#endif

}  // namespace

std::unique_ptr<AllocatorPolicy> createVmaAllocatorPolicy() {
#if defined(LOOM_VMA_FOUND)
    return std::make_unique<VmaAllocatorPolicy>();
#else
    return std::make_unique<HeapAllocatorPolicy>(
        "UnavailableVmaAllocatorPolicy", false, false);
#endif
}

std::unique_ptr<AllocatorPolicy> createCustomAllocatorPolicy() {
    return std::make_unique<HeapAllocatorPolicy>("CustomAllocatorPolicy", false);
}

std::unique_ptr<AllocatorPolicy> createExternalMemoryPolicy() {
    return std::make_unique<HeapAllocatorPolicy>("ExternalMemoryPolicy", true);
}

#if defined(LOOM_VMA_FOUND)
namespace detail {

void VulkanAllocatorBinding::attachPolicyServices(
    const PolicyServices& services) {
    if (services.context != nullptr) {
        attachVma(services.context->device(),
                  services.context->vmaAllocator());
    }
}

void VulkanAllocatorBinding::detachPolicyServices() noexcept {
    detachVma();
}

VulkanAllocatorBinding* asVulkanAllocatorBinding(
    AllocatorPolicy& policy) noexcept {
    return dynamic_cast<VulkanAllocatorBinding*>(&policy);
}

}  // namespace detail
#endif

}  // namespace loom
