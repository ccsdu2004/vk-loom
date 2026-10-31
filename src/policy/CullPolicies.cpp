#include <loom/policy/CullPolicy.h>

#include <glm/glm.hpp>

#include <array>
#include <cmath>

namespace loom {

namespace {

glm::vec4 matrixRow(const glm::mat4& matrix, int row) {
    return glm::vec4(matrix[0][row], matrix[1][row], matrix[2][row],
                     matrix[3][row]);
}

std::array<glm::vec4, 6> extractFrustumPlanes(const glm::mat4& clip) {
    const glm::vec4 row0 = matrixRow(clip, 0);
    const glm::vec4 row1 = matrixRow(clip, 1);
    const glm::vec4 row2 = matrixRow(clip, 2);
    const glm::vec4 row3 = matrixRow(clip, 3);

    return {row3 + row0, row3 - row0, row3 + row1,
            row3 - row1, row2, row3 - row2};
}

bool isOutside(const glm::vec4& plane, const BoundingBox& bounds) {
    const glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extents = (bounds.max - bounds.min) * 0.5f;

    const float distance = plane.x * center.x + plane.y * center.y +
                           plane.z * center.z + plane.w;
    const float radius = std::abs(plane.x) * extents.x +
                         std::abs(plane.y) * extents.y +
                         std::abs(plane.z) * extents.z;
    return distance + radius < 0.0f;
}

}  // namespace

const char* NoneCullPolicy::name() const noexcept {
    return "NoneCullPolicy";
}

std::vector<RenderItem> NoneCullPolicy::cull(
    std::span<const RenderItem> items, const FrameContext& frame,
    const FrameParams& params) {
    (void)frame;
    (void)params;
    return std::vector<RenderItem>(items.begin(), items.end());
}

const char* FrustumCullPolicy::name() const noexcept {
    return "FrustumCullPolicy";
}

std::vector<RenderItem> FrustumCullPolicy::cull(
    std::span<const RenderItem> items, const FrameContext& frame,
    const FrameParams& params) {
    (void)frame;

    const std::array<glm::vec4, 6> planes =
        extractFrustumPlanes(params.projection_matrix * params.view_matrix);

    std::vector<RenderItem> visible;
    visible.reserve(items.size());
    for (const RenderItem& item : items) {
        if (!item.bounds.isValid()) {
            visible.push_back(item);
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
            visible.push_back(item);
        }
    }
    return visible;
}

}  // namespace loom
