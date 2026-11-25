#pragma once

#include <glm/glm.hpp>

#include <limits>
#include <span>

namespace loom {

struct BoundingBox {
    glm::vec3 min{std::numeric_limits<float>::infinity()};
    glm::vec3 max{-std::numeric_limits<float>::infinity()};

    bool isValid() const noexcept;

    static BoundingBox fromPositions(std::span<const glm::vec3> positions);
};

BoundingBox transformBounds(const BoundingBox& local, const glm::mat4& transform);

}  // namespace loom
