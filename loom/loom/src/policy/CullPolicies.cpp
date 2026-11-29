#include <loom/policy/CullPolicy.h>

#include "GpuDrivenPoliciesInternal.h"

#include "device/VulkanContext.h"
#include "device/VulkanGpuDriven.h"
#include "device/VulkanPipelineCache.h"

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <memory>
#include <utility>

namespace loom {
namespace {


class FrustumCuller final {
public:
    static glm::vec4 matrixRow(const glm::mat4& matrix, int row) {
        return glm::vec4(matrix[0][row], matrix[1][row], matrix[2][row],
                         matrix[3][row]);
    }

    static std::array<glm::vec4, 6> extractFrustumPlanes(
        const glm::mat4& clip) {
        const glm::vec4 row0 = matrixRow(clip, 0);
        const glm::vec4 row1 = matrixRow(clip, 1);
        const glm::vec4 row2 = matrixRow(clip, 2);
        const glm::vec4 row3 = matrixRow(clip, 3);

        return {row3 + row0, row3 - row0, row3 + row1,
                row3 - row1, row2, row3 - row2};
    }

    static bool isOutside(const glm::vec4& plane, const BoundingBox& bounds) {
        const glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
        const glm::vec3 extents = (bounds.max - bounds.min) * 0.5f;

        const float distance = plane.x * center.x + plane.y * center.y +
                               plane.z * center.z + plane.w;
        const float radius = std::abs(plane.x) * extents.x +
                             std::abs(plane.y) * extents.y +
                             std::abs(plane.z) * extents.z;
        return distance + radius < 0.0f;
    }

    static void cull(std::span<const RenderItem> items,
                     const FrameParams& params,
                     std::vector<uint32_t>& visible_indices) {
        const std::array<glm::vec4, 6> planes = extractFrustumPlanes(
            params.projection_matrix * params.view_matrix);

        visible_indices.clear();
        visible_indices.reserve(items.size());
        for (uint32_t index = 0; index < items.size(); ++index) {
            const RenderItem& item = items[index];
            if (!item.bounds.isValid()) {
                visible_indices.push_back(index);
                continue;
            }

            bool culled = false;
            for (const glm::vec4& plane : planes) {
                if (isOutside(plane, item.bounds)) {
                    culled = true;
                    break;
                }
            }
            if (!culled) {
                visible_indices.push_back(index);
            }
        }
    }
};

class NoneCullPolicy final : public CullPolicy {
public:
    const char* name() const noexcept override;
    void cull(std::span<const RenderItem> items, const FrameContext& frame,
              const FrameParams& params,
              std::vector<uint32_t>& visible_indices) override;
};

class FrustumCullPolicy final : public CullPolicy {
public:
    const char* name() const noexcept override;
    void cull(std::span<const RenderItem> items, const FrameContext& frame,
              const FrameParams& params,
              std::vector<uint32_t>& visible_indices) override;
};

class GpuCullPolicy final : public CullPolicy,
                            public detail::GpuCullBackendBinding {
public:
    const char* name() const noexcept override;
    void cull(std::span<const RenderItem> items, const FrameContext& frame,
              const FrameParams& params,
              std::vector<uint32_t>& visible_indices) override;
    bool gpuResult(GpuCullResult& result) const noexcept override;
    bool requiresGpuBackend() const noexcept override;

    void setGpuDrivenBackend(
        std::shared_ptr<detail::GpuDrivenBackend> backend) override;

private:
    std::shared_ptr<detail::GpuDrivenBackend> backend_;
    detail::GpuDrivenFrame                    frame_result_;
};

const char* NoneCullPolicy::name() const noexcept {
    return "NoneCullPolicy";
}

void NoneCullPolicy::cull(std::span<const RenderItem> items,
                          const FrameContext& frame, const FrameParams& params,
                          std::vector<uint32_t>& visible_indices) {
    (void)frame;
    (void)params;

    visible_indices.clear();
    visible_indices.reserve(items.size());
    for (uint32_t index = 0; index < items.size(); ++index) {
        visible_indices.push_back(index);
    }
}

const char* FrustumCullPolicy::name() const noexcept {
    return "FrustumCullPolicy";
}

void FrustumCullPolicy::cull(std::span<const RenderItem> items,
                             const FrameContext& frame, const FrameParams& params,
                             std::vector<uint32_t>& visible_indices) {
    (void)frame;
    FrustumCuller::cull(items, params, visible_indices);
}

const char* GpuCullPolicy::name() const noexcept {
    return "GpuCullPolicy";
}

bool GpuCullPolicy::requiresGpuBackend() const noexcept { return true; }

void GpuCullPolicy::cull(std::span<const RenderItem> items,
                         const FrameContext& frame, const FrameParams& params,
                         std::vector<uint32_t>& visible_indices) {
    frame_result_ = {};
    if (backend_ != nullptr && backend_->ready()) {
        const detail::GpuDrivenFrame& result = backend_->recordCull(
            frame.commandBuffer(), items, params, frame);
        if (result.valid) {
            frame_result_ = result;
            visible_indices.clear();
            visible_indices.reserve(items.size());
            for (uint32_t index = 0; index < items.size(); ++index) {
                visible_indices.push_back(index);
            }
            return;
        }
    }

    FrustumCuller::cull(items, params, visible_indices);
}

bool GpuCullPolicy::gpuResult(GpuCullResult& result) const noexcept {
    if (!frame_result_.valid) {
        return false;
    }
    result.indirect_commands = frame_result_.indirect_commands;
    result.indirect_stride = frame_result_.indirect_stride;
    result.valid = true;
    return true;
}

void GpuCullPolicy::setGpuDrivenBackend(
    std::shared_ptr<detail::GpuDrivenBackend> backend) {
    backend_ = std::move(backend);
}

}  // namespace

namespace detail {

GpuCullBackendBinding* asGpuCullBackendBinding(CullPolicy& policy) noexcept {
    return dynamic_cast<GpuCullBackendBinding*>(&policy);
}

}  // namespace detail

std::unique_ptr<CullPolicy> createNoneCullPolicy() {
    return std::make_unique<NoneCullPolicy>();
}

std::unique_ptr<CullPolicy> createFrustumCullPolicy() {
    return std::make_unique<FrustumCullPolicy>();
}

std::unique_ptr<CullPolicy> createGpuCullPolicy() {
    return std::make_unique<GpuCullPolicy>();
}

namespace detail {

void GpuCullBackendBinding::attachPolicyServices(
    const PolicyServices& services) {
    if (services.context == nullptr || services.gpu_driven == nullptr) {
        return;
    }
    if (*services.gpu_driven == nullptr && services.context->supportsCompute() &&
        services.pipeline_cache != nullptr) {
        *services.gpu_driven =
            std::make_shared<VulkanGpuDrivenBackend>(
                *services.context, *services.pipeline_cache);
    }
    setGpuDrivenBackend(*services.gpu_driven);
}

void GpuCullBackendBinding::detachPolicyServices() noexcept {
    setGpuDrivenBackend(nullptr);
}

}  // namespace detail

}  // namespace loom
