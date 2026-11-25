#pragma once

#include <loom/policy/AllocatorPolicy.h>

#if defined(LOOM_VMA_FOUND)
#include <vk_mem_alloc.h>

namespace loom::detail {

class VulkanAllocatorBinding {
public:
    virtual ~VulkanAllocatorBinding() = default;

    virtual void attachVma(VkDevice device, VmaAllocator allocator) = 0;
    virtual void detachVma() = 0;
};

VulkanAllocatorBinding* asVulkanAllocatorBinding(
    AllocatorPolicy& policy) noexcept;

}  // namespace loom::detail

#endif
