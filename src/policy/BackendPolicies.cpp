#include <loom/policy/BackendPolicy.h>

#include <memory>

namespace loom {
namespace {

class DynamicRenderingBackend final : public BackendPolicy {
public:
    const char* name() const noexcept override;
    bool supportsComputePasses() const noexcept override;
    bool supportsSubpassInput() const noexcept override;
    bool supportsDynamicRendering() const noexcept override;
};

class LegacyRenderPassBackend final : public BackendPolicy {
public:
    const char* name() const noexcept override;
    bool supportsComputePasses() const noexcept override;
    bool supportsSubpassInput() const noexcept override;
    bool supportsDynamicRendering() const noexcept override;
};

const char* DynamicRenderingBackend::name() const noexcept {
    return "DynamicRenderingBackend";
}

bool DynamicRenderingBackend::supportsComputePasses() const noexcept {
    return true;
}

bool DynamicRenderingBackend::supportsSubpassInput() const noexcept {
    return false;
}

bool DynamicRenderingBackend::supportsDynamicRendering() const noexcept {
    return true;
}

const char* LegacyRenderPassBackend::name() const noexcept {
    return "LegacyRenderPassBackend";
}

bool LegacyRenderPassBackend::supportsComputePasses() const noexcept {
    return false;
}

bool LegacyRenderPassBackend::supportsSubpassInput() const noexcept {
    return true;
}

bool LegacyRenderPassBackend::supportsDynamicRendering() const noexcept {
    return false;
}

}  // namespace

std::unique_ptr<BackendPolicy> createDynamicRenderingBackend() {
    return std::make_unique<DynamicRenderingBackend>();
}

std::unique_ptr<BackendPolicy> createLegacyRenderPassBackend() {
    return std::make_unique<LegacyRenderPassBackend>();
}

}  // namespace loom
