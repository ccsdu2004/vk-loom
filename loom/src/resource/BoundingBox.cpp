#include <loom/BoundingBox.h>

#include <cmath>

namespace loom {

bool BoundingBox::isValid() const noexcept {
    if (std::isnan(min.x) || std::isnan(min.y) || std::isnan(min.z) ||
        std::isnan(max.x) || std::isnan(max.y) || std::isnan(max.z)) {
        return false;
    }
    return min.x <= max.x && min.y <= max.y && min.z <= max.z;
}

BoundingBox BoundingBox::fromPositions(std::span<const glm::vec3> positions) {
    BoundingBox box;
    for (const glm::vec3& position : positions) {
        box.min = glm::min(box.min, position);
        box.max = glm::max(box.max, position);
    }
    return box;
}

BoundingBox transformBounds(const BoundingBox& local, const glm::mat4& transform) {
    if (!local.isValid()) {
        return {};
    }

    const glm::vec3 corners[8] = {
        {local.min.x, local.min.y, local.min.z},
        {local.max.x, local.min.y, local.min.z},
        {local.min.x, local.max.y, local.min.z},
        {local.max.x, local.max.y, local.min.z},
        {local.min.x, local.min.y, local.max.z},
        {local.max.x, local.min.y, local.max.z},
        {local.min.x, local.max.y, local.max.z},
        {local.max.x, local.max.y, local.max.z},
    };

    BoundingBox box;
    for (const glm::vec3& corner : corners) {
        const glm::vec3 world = glm::vec3(transform * glm::vec4(corner, 1.0f));
        box.min = glm::min(box.min, world);
        box.max = glm::max(box.max, world);
    }
    return box;
}

}  // namespace loom
