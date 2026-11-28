#pragma once

#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <limits>

namespace loom::manipulator {

enum class Kind : uint8_t {
    Translate,
    Rotate,
    Scale,
    Universal,
    UniformScale,
    Free,
    Linear,
    Custom,
};
enum class Handle : uint8_t { None, X, Y, Z, XY, YZ, ZX, Screen };

using DofMask = uint32_t;

struct LOOM_MANIPULATOR_API Dof {
    static constexpr DofMask TranslationX = 1u << 0;
    static constexpr DofMask TranslationY = 1u << 1;
    static constexpr DofMask TranslationZ = 1u << 2;
    static constexpr DofMask RotationX = 1u << 3;
    static constexpr DofMask RotationY = 1u << 4;
    static constexpr DofMask RotationZ = 1u << 5;
    static constexpr DofMask ScaleX = 1u << 6;
    static constexpr DofMask ScaleY = 1u << 7;
    static constexpr DofMask ScaleZ = 1u << 8;
    static constexpr DofMask Translation =
        TranslationX | TranslationY | TranslationZ;
    static constexpr DofMask Rotation = RotationX | RotationY | RotationZ;
    static constexpr DofMask Scale = ScaleX | ScaleY | ScaleZ;
    static constexpr DofMask All = Translation | Rotation | Scale;
};

struct LOOM_MANIPULATOR_API Ray {
    glm::dvec3 origin{0.0};
    glm::dvec3 direction{0.0, 0.0, -1.0};
};

struct LOOM_MANIPULATOR_API Hit {
    Handle handle = Handle::None;
    double distance = std::numeric_limits<double>::infinity();
    bool valid() const noexcept { return handle != Handle::None; }
};

struct LOOM_MANIPULATOR_API TransformDelta {
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 scale{1.0};
};

}  // namespace loom::manipulator
