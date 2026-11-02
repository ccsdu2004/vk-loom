#pragma once

#include <loom/Error.h>

#include <cstdint>
#include <memory>

namespace loom {

struct AllocationRequest {
    uint64_t size_bytes = 0;
    uint64_t alignment = 1;
    uint32_t usage_flags = 0;
};

struct Allocation {
    void*    handle = nullptr;
    void*    mapped = nullptr;
    uint64_t size_bytes = 0;
    uint64_t alignment = 1;
};

class AllocatorPolicy {
public:
    virtual ~AllocatorPolicy() = default;

    virtual const char* name() const noexcept = 0;

    virtual Expected<Allocation, Error> allocate(
        const AllocationRequest& request) = 0;
    virtual void free(Allocation& allocation) noexcept = 0;

    virtual bool supportsExternalMemory() const noexcept = 0;
};

std::unique_ptr<AllocatorPolicy> createVmaAllocatorPolicy();
std::unique_ptr<AllocatorPolicy> createCustomAllocatorPolicy();
std::unique_ptr<AllocatorPolicy> createExternalMemoryPolicy();

}  // namespace loom
