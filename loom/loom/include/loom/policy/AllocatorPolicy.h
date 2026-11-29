#pragma once

#include <loom/Export.h>

#include <loom/Error.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace loom {

enum class AllocationKind : uint8_t { Buffer, Image };

struct LOOM_API ImageAllocationDesc {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
    uint32_t mip_levels = 1;
    uint32_t array_layers = 1;
    uint32_t samples = 1;
    uint32_t format = 0;  // VkFormat
    uint32_t usage = 0;   // VkImageUsageFlags
    // More than one entry requests VK_SHARING_MODE_CONCURRENT.
    std::vector<uint32_t> concurrent_families;
};

struct LOOM_API AllocationRequest {
    AllocationKind kind = AllocationKind::Buffer;
    uint64_t size_bytes = 0;
    uint64_t alignment = 1;
    uint32_t usage_flags = 0;        // VkBufferUsageFlags
    uint32_t memory_properties = 0;  // VkMemoryPropertyFlags
    // More than one entry requests VK_SHARING_MODE_CONCURRENT.
    std::vector<uint32_t> concurrent_families;
    ImageAllocationDesc image;
};

struct LOOM_API Allocation {
    AllocationKind kind = AllocationKind::Buffer;
    void*    handle = nullptr;      // VkBuffer / VkImage when GPU-backed
    void*    memory = nullptr;      // VkDeviceMemory
    void*    allocation = nullptr;  // backend allocation handle (VMA)
    void*    mapped = nullptr;
    uint64_t size_bytes = 0;
    uint64_t alignment = 1;
};

class LOOM_API AllocatorPolicy {
public:
    virtual ~AllocatorPolicy() = default;

    virtual const char* name() const noexcept = 0;

    virtual Expected<Allocation, Error> allocate(
        const AllocationRequest& request) = 0;
    virtual void free(Allocation& allocation) noexcept = 0;

    virtual bool supportsExternalMemory() const noexcept = 0;

    // True when the policy backend is actually available in this build.
    virtual bool isAvailable() const noexcept { return true; }

    // True when allocate() returns Vulkan buffers (handle == VkBuffer).
    virtual bool supportsGpuAllocation() const noexcept { return false; }
};

LOOM_API std::unique_ptr<AllocatorPolicy> createVmaAllocatorPolicy();
LOOM_API std::unique_ptr<AllocatorPolicy> createCustomAllocatorPolicy();
LOOM_API std::unique_ptr<AllocatorPolicy> createExternalMemoryPolicy();

}  // namespace loom
