#include <loom_ext/manipulator/CameraManipulator.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace loom::manipulator {
namespace {

glm::dvec3 orbitForward(double yaw, double pitch) {
    return glm::dvec3(std::cos(pitch) * std::sin(yaw),
                      std::sin(pitch),
                      std::cos(pitch) * std::cos(yaw));
}

}  // namespace

void OrbitCameraManipulator::setTarget(const glm::dvec3& target) noexcept {
    target_ = target;
}

const glm::dvec3& OrbitCameraManipulator::target() const noexcept {
    return target_;
}

void OrbitCameraManipulator::setDistance(double distance) noexcept {
    distance_ = std::clamp(distance, min_distance_, max_distance_);
}

double OrbitCameraManipulator::distance() const noexcept { return distance_; }

void OrbitCameraManipulator::setYawPitch(double yaw, double pitch) noexcept {
    yaw_ = yaw;
    pitch_ = std::clamp(pitch, -1.5, 1.5);
}

double OrbitCameraManipulator::yaw() const noexcept { return yaw_; }

double OrbitCameraManipulator::pitch() const noexcept { return pitch_; }

void OrbitCameraManipulator::setRotateSpeed(
    double radians_per_pixel) noexcept {
    rotate_speed_ = radians_per_pixel;
}

void OrbitCameraManipulator::setPanSpeed(double units_per_pixel) noexcept {
    pan_speed_ = units_per_pixel;
}

void OrbitCameraManipulator::setZoomSpeed(double units_per_scroll) noexcept {
    zoom_speed_ = units_per_scroll;
}

void OrbitCameraManipulator::setDistanceLimits(double minimum,
                                               double maximum) noexcept {
    min_distance_ = std::max(0.0001, minimum);
    max_distance_ = std::max(min_distance_, maximum);
    distance_ = std::clamp(distance_, min_distance_, max_distance_);
}

glm::dvec3 OrbitCameraManipulator::position() const noexcept {
    return target_ + orbitForward(yaw_, pitch_) * distance_;
}

bool OrbitCameraManipulator::handle(const CameraInput& input,
                                    Camera& camera) {
    bool changed = false;
    if (input.left_down &&
        (input.delta.x != 0.0 || input.delta.y != 0.0)) {
        yaw_ += input.delta.x * rotate_speed_;
        pitch_ = std::clamp(pitch_ - input.delta.y * rotate_speed_, -1.5,
                            1.5);
        changed = true;
    }
    if (input.middle_down || input.right_down) {
        const glm::dvec3 forward =
            glm::normalize(target_ - position());
        const glm::dvec3 right =
            glm::normalize(glm::cross(glm::dvec3(0.0, 1.0, 0.0), forward));
        const glm::dvec3 up = glm::normalize(glm::cross(forward, right));
        target_ += right * (-input.delta.x * pan_speed_ * distance_) +
                   up * (input.delta.y * pan_speed_ * distance_);
        changed = true;
    }
    if (input.scroll != 0.0) {
        distance_ = std::clamp(
            distance_ * std::exp(-input.scroll * zoom_speed_), min_distance_,
            max_distance_);
        changed = true;
    }
    if (changed) {
        apply(camera);
    }
    return changed;
}

void OrbitCameraManipulator::apply(Camera& camera) const {
    camera.lookAt(glm::vec3(position()), glm::vec3(target_),
                  glm::vec3(0.0, 1.0, 0.0));
}

void FlyCameraManipulator::setPosition(
    const glm::dvec3& position) noexcept {
    position_ = position;
}

const glm::dvec3& FlyCameraManipulator::position() const noexcept {
    return position_;
}

void FlyCameraManipulator::setYawPitch(double yaw, double pitch) noexcept {
    yaw_ = yaw;
    pitch_ = std::clamp(pitch, min_pitch_, max_pitch_);
}

double FlyCameraManipulator::yaw() const noexcept { return yaw_; }

double FlyCameraManipulator::pitch() const noexcept { return pitch_; }

void FlyCameraManipulator::setMoveSpeed(double units_per_second) noexcept {
    move_speed_ = units_per_second;
}

void FlyCameraManipulator::setRotateSpeed(
    double radians_per_pixel) noexcept {
    rotate_speed_ = radians_per_pixel;
}

void FlyCameraManipulator::setPitchLimits(double minimum,
                                          double maximum) noexcept {
    min_pitch_ = minimum;
    max_pitch_ = std::max(minimum, maximum);
    pitch_ = std::clamp(pitch_, min_pitch_, max_pitch_);
}

glm::dvec3 FlyCameraManipulator::forward() const noexcept {
    return orbitForward(yaw_, pitch_);
}

glm::dvec3 FlyCameraManipulator::right() const noexcept {
    return glm::normalize(glm::cross(glm::dvec3(0.0, 1.0, 0.0),
                                     forward()));
}

glm::dvec3 FlyCameraManipulator::up() const noexcept {
    return glm::normalize(glm::cross(forward(), right()));
}

bool FlyCameraManipulator::handle(const CameraInput& input, Camera& camera) {
    bool changed = false;
    if (input.right_down &&
        (input.delta.x != 0.0 || input.delta.y != 0.0)) {
        yaw_ += input.delta.x * rotate_speed_;
        pitch_ = std::clamp(pitch_ - input.delta.y * rotate_speed_,
                            min_pitch_, max_pitch_);
        changed = true;
    }
    if (input.movement != glm::dvec3(0.0) && input.delta_seconds > 0.0) {
        position_ += (right() * input.movement.x +
                      up() * input.movement.y +
                      forward() * input.movement.z) *
                     (move_speed_ * input.delta_seconds);
        changed = true;
    }
    if (changed) {
        apply(camera);
    }
    return changed;
}

void FlyCameraManipulator::apply(Camera& camera) const {
    camera.lookAt(glm::vec3(position_),
                  glm::vec3(position_ + forward()), glm::vec3(up()));
}

void FirstPersonCameraManipulator::setPosition(
    const glm::dvec3& position) noexcept {
    position_ = position;
}

const glm::dvec3& FirstPersonCameraManipulator::position() const noexcept {
    return position_;
}

void FirstPersonCameraManipulator::setYawPitch(double yaw,
                                               double pitch) noexcept {
    yaw_ = yaw;
    pitch_ = std::clamp(pitch, min_pitch_, max_pitch_);
}

double FirstPersonCameraManipulator::yaw() const noexcept { return yaw_; }

double FirstPersonCameraManipulator::pitch() const noexcept { return pitch_; }

void FirstPersonCameraManipulator::setMoveSpeed(
    double units_per_second) noexcept {
    move_speed_ = units_per_second;
}

void FirstPersonCameraManipulator::setRotateSpeed(
    double radians_per_pixel) noexcept {
    rotate_speed_ = radians_per_pixel;
}

void FirstPersonCameraManipulator::setPitchLimits(double minimum,
                                                  double maximum) noexcept {
    min_pitch_ = minimum;
    max_pitch_ = std::max(minimum, maximum);
    pitch_ = std::clamp(pitch_, min_pitch_, max_pitch_);
}

bool FirstPersonCameraManipulator::handle(const CameraInput& input,
                                          Camera& camera) {
    bool changed = false;
    if (input.right_down &&
        (input.delta.x != 0.0 || input.delta.y != 0.0)) {
        yaw_ += input.delta.x * rotate_speed_;
        pitch_ = std::clamp(pitch_ - input.delta.y * rotate_speed_,
                            min_pitch_, max_pitch_);
        changed = true;
    }
    if (input.movement != glm::dvec3(0.0) && input.delta_seconds > 0.0) {
        const glm::dvec3 forward_flat(std::sin(yaw_), 0.0, std::cos(yaw_));
        const glm::dvec3 right_flat(std::cos(yaw_), 0.0, -std::sin(yaw_));
        position_ += (right_flat * input.movement.x +
                      forward_flat * input.movement.z) *
                     (move_speed_ * input.delta_seconds);
        changed = true;
    }
    if (changed) {
        apply(camera);
    }
    return changed;
}

void FirstPersonCameraManipulator::apply(Camera& camera) const {
    const glm::dvec3 forward = orbitForward(yaw_, pitch_);
    camera.lookAt(glm::vec3(position_), glm::vec3(position_ + forward),
                  glm::vec3(0.0, 1.0, 0.0));
}

}  // namespace loom::manipulator

