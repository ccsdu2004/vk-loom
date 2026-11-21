#pragma once

#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <limits>

namespace loom::manipulator {

enum class Kind : uint8_t {
    Translate, Rotate, Scale, Universal, UniformScale
};
enum class Handle : uint8_t { None, X, Y, Z, XY, YZ, ZX, Screen };

struct Ray {
    glm::dvec3 origin{0.0};
    glm::dvec3 direction{0.0, 0.0, -1.0};
};

struct Hit {
    Handle handle = Handle::None;
    double distance = std::numeric_limits<double>::infinity();
    bool valid() const noexcept { return handle != Handle::None; }
};

struct TransformDelta {
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 scale{1.0};
};

}  // namespace loom::manipulator
