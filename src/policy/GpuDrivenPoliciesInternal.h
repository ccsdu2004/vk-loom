#pragma once

#include <loom/internal/GpuDriven.h>
#include <loom/policy/CullPolicy.h>

#include <memory>

namespace loom::detail {

class GpuCullBackendBinding {
public:
    virtual ~GpuCullBackendBinding() = default;
    virtual void setGpuDrivenBackend(
        std::shared_ptr<GpuDrivenBackend> backend) = 0;
};

GpuCullBackendBinding* asGpuCullBackendBinding(CullPolicy& policy) noexcept;

}  // namespace loom::detail
