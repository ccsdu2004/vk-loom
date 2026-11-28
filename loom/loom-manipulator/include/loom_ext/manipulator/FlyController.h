#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/scene/Scene.h>

namespace loom::manipulator {

// Local-space flight input: x = right, y = up, z = forward.
struct LOOM_MANIPULATOR_API FlyInput {
    glm::dvec3 movement{0.0};
    double     yaw = 0.0;
    double     pitch = 0.0;
};

class LOOM_MANIPULATOR_API FlyController {
public:
    FlyController() = default;
    explicit FlyController(scene::Transform transform);

    void setTransform(scene::Transform transform);
    const scene::Transform& transform() const noexcept;

    void setMoveSpeed(double units_per_second) noexcept;
    void setRotationSpeed(double radians_per_second) noexcept;

    void update(const FlyInput& input, double delta_seconds);

private:
    scene::Transform transform_{};
    double           move_speed_ = 4.0;
    double           rotation_speed_ = 1.5;
};

}  // namespace loom::manipulator
