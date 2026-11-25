#include <loom_ext/manipulator/FlyController.h>

#include <glm/gtc/quaternion.hpp>

#include <cmath>

namespace loom::manipulator {

FlyController::FlyController(scene::Transform transform)
    : transform_(transform) {}

void FlyController::setTransform(scene::Transform transform) {
    transform_ = transform;
}

const scene::Transform& FlyController::transform() const noexcept {
    return transform_;
}

void FlyController::setMoveSpeed(double units_per_second) noexcept {
    move_speed_ = units_per_second;
}

void FlyController::setRotationSpeed(double radians_per_second) noexcept {
    rotation_speed_ = radians_per_second;
}

void FlyController::update(const FlyInput& input, double delta_seconds) {
    if (delta_seconds <= 0.0 || !std::isfinite(delta_seconds)) {
        return;
    }
    const glm::dquat yaw = glm::angleAxis(
        input.yaw * rotation_speed_ * delta_seconds,
        glm::dvec3(0.0, 1.0, 0.0));
    const glm::dquat pitch = glm::angleAxis(
        input.pitch * rotation_speed_ * delta_seconds,
        glm::dvec3(1.0, 0.0, 0.0));
    transform_.rotation =
        glm::normalize(transform_.rotation * yaw * pitch);
    transform_.translation +=
        transform_.rotation * (input.movement * move_speed_ * delta_seconds);
}

}  // namespace loom::manipulator

