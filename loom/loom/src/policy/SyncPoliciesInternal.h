#pragma once

#include <loom/policy/SyncPolicy.h>

#include "PolicyServiceHost.h"

#include <vulkan/vulkan.h>

namespace loom::detail {

class VulkanSyncPolicy : public PolicyServiceAware {
public:
    virtual ~VulkanSyncPolicy() = default;
    virtual bool initialize(VkDevice device, uint32_t frame_count) = 0;
    virtual bool ready() const noexcept = 0;
    virtual VkFence fenceForSlot(uint32_t slot) const noexcept {
        (void)slot;
        return VK_NULL_HANDLE;
    }
    virtual void recoverSlot(uint32_t slot) noexcept { (void)slot; }

    void attachPolicyServices(const PolicyServices& services) override;
    void detachPolicyServices() noexcept override;
};

VulkanSyncPolicy* asVulkanSyncPolicy(SyncPolicy& policy) noexcept;

}  // namespace loom::detail
