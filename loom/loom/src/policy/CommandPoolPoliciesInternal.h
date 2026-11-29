#pragma once

#include <loom/policy/CommandPoolPolicy.h>

#include "PolicyServiceHost.h"

#include <vulkan/vulkan.h>

namespace loom::detail {

class VulkanCommandPoolPolicy : public PolicyServiceAware {
public:
    virtual ~VulkanCommandPoolPolicy() = default;
    virtual bool initialize(VkDevice device, uint32_t queue_family) = 0;
    virtual VkCommandPool pool(CommandPoolToken token) const noexcept = 0;
    virtual VkCommandBuffer commandBuffer(
        CommandPoolToken token) const noexcept = 0;

    void attachPolicyServices(const PolicyServices& services) override;
    void detachPolicyServices() noexcept override;
};

VulkanCommandPoolPolicy* asVulkanCommandPoolPolicy(
    CommandPoolPolicy& policy) noexcept;

}  // namespace loom::detail
