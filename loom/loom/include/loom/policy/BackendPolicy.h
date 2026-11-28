#pragma once

#include <loom/Export.h>

#include <memory>

namespace loom {

class LOOM_API BackendPolicy {
public:
    virtual ~BackendPolicy() = default;

    virtual const char* name() const noexcept = 0;

    virtual bool supportsComputePasses() const noexcept = 0;
    virtual bool supportsSubpassInput() const noexcept = 0;
    virtual bool supportsDynamicRendering() const noexcept = 0;
};

LOOM_API std::unique_ptr<BackendPolicy> createDynamicRenderingBackend();
LOOM_API std::unique_ptr<BackendPolicy> createLegacyRenderPassBackend();

}  // namespace loom
