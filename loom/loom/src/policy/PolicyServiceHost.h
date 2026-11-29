#pragma once

#include <memory>

namespace loom {
struct Profile;
}

namespace loom::detail {

class VulkanContext;
class VulkanPipelineCache;
class GpuDrivenBackend;

// Services available to policies that need backend-specific initialization.
// Only internal policy implementations should consume this; public policy
// interfaces remain backend-neutral.
struct PolicyServices {
    VulkanContext*                     context = nullptr;
    VulkanPipelineCache*               pipeline_cache = nullptr;
    std::shared_ptr<GpuDrivenBackend>* gpu_driven = nullptr;
};

// Optional interface for policies that need to attach/detach backend services.
// Renderer only depends on this narrow interface, not on concrete Vulkan policy
// types.
class PolicyServiceAware {
public:
    virtual ~PolicyServiceAware() = default;
    virtual void attachPolicyServices(const PolicyServices& services) = 0;
    virtual void detachPolicyServices() noexcept = 0;
};

template <typename Policy>
void attachPolicyServices(Policy& policy, const PolicyServices& services) {
    if (auto* aware = dynamic_cast<PolicyServiceAware*>(&policy)) {
        aware->attachPolicyServices(services);
    }
}

template <typename Policy>
void detachPolicyServices(Policy& policy) noexcept {
    if (auto* aware = dynamic_cast<PolicyServiceAware*>(&policy)) {
        aware->detachPolicyServices();
    }
}

template <typename Policy>
void attachPolicyServices(std::unique_ptr<Policy>& policy,
                          const PolicyServices& services) {
    if (policy) {
        attachPolicyServices(*policy, services);
    }
}

template <typename Policy>
void detachPolicyServices(std::unique_ptr<Policy>& policy) noexcept {
    if (policy) {
        detachPolicyServices(*policy);
    }
}

void attachPolicyServices(Profile& profile, const PolicyServices& services);
void detachPolicyServices(Profile& profile) noexcept;

}  // namespace loom::detail
