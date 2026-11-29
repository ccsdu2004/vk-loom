#pragma once

#include <loom/internal/GpuDriven.h>
#include <loom/policy/CullPolicy.h>

#include "PolicyServiceHost.h"

#include <memory>

namespace loom::detail {

class GpuCullBackendBinding : public PolicyServiceAware {
public:
    virtual ~GpuCullBackendBinding() = default;
    virtual void setGpuDrivenBackend(
        std::shared_ptr<GpuDrivenBackend> backend) = 0;

    void attachPolicyServices(const PolicyServices& services) override;
    void detachPolicyServices() noexcept override;
};

GpuCullBackendBinding* asGpuCullBackendBinding(CullPolicy& policy) noexcept;

}  // namespace loom::detail
