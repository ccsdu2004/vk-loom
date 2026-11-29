#pragma once

#include <loom/policy/AllocatorPolicy.h>

#include "PolicyServiceHost.h"

#if defined(LOOM_VMA_FOUND)
#include <vk_mem_alloc.h>

namespace loom::detail {

class VulkanAllocatorBinding : public PolicyServiceAware {
public:
    virtual ~VulkanAllocatorBinding() = default;

    virtual void attachVma(VkDevice device, VmaAllocator allocator) = 0;
    virtual void detachVma() = 0;

    void attachPolicyServices(const PolicyServices& services) override;
    void detachPolicyServices() noexcept override;
};

VulkanAllocatorBinding* asVulkanAllocatorBinding(
    AllocatorPolicy& policy) noexcept;

}  // namespace loom::detail

#endif
