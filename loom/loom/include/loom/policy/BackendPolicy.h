#pragma once

#include <memory>

namespace loom {

class BackendPolicy {
public:
    virtual ~BackendPolicy() = default;

    virtual const char* name() const noexcept = 0;

    virtual bool supportsComputePasses() const noexcept = 0;
    virtual bool supportsSubpassInput() const noexcept = 0;
    virtual bool supportsDynamicRendering() const noexcept = 0;
};

std::unique_ptr<BackendPolicy> createDynamicRenderingBackend();
std::unique_ptr<BackendPolicy> createLegacyRenderPassBackend();

}  // namespace loom
