#include <loom/policy/AllocatorPolicy.h>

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

class HeapAllocatorPolicy final : public AllocatorPolicy {
public:
    HeapAllocatorPolicy(const char* name, bool supports_external_memory) noexcept
        : name_(name), supports_external_memory_(supports_external_memory) {}

    const char* name() const noexcept override;
    Expected<Allocation, Error> allocate(
        const AllocationRequest& request) override;
    void free(Allocation& allocation) noexcept override;
    bool supportsExternalMemory() const noexcept override;

private:
    const char* name_;
    bool        supports_external_memory_;
};

const char* HeapAllocatorPolicy::name() const noexcept {
    return name_;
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

}  // namespace

std::unique_ptr<AllocatorPolicy> createVmaAllocatorPolicy() {
    return std::make_unique<HeapAllocatorPolicy>("VmaAllocatorPolicy", false);
}

std::unique_ptr<AllocatorPolicy> createCustomAllocatorPolicy() {
    return std::make_unique<HeapAllocatorPolicy>("CustomAllocatorPolicy", false);
}

std::unique_ptr<AllocatorPolicy> createExternalMemoryPolicy() {
    return std::make_unique<HeapAllocatorPolicy>("ExternalMemoryPolicy", true);
}

}  // namespace loom
