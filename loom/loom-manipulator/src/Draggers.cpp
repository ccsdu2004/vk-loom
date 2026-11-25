#include <loom_ext/manipulator/Draggers.h>

#include <loom_ext/manipulator/HitTester.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace loom::manipulator {
namespace {

double rayPointDistance(const Ray& ray, const glm::dvec3& point) {
    const glm::dvec3 to_point = point - ray.origin;
    const double projection = glm::dot(to_point, ray.direction);
    if (projection < 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    return glm::length(to_point - ray.direction * projection);
}

Handle handleForAxis(const glm::dvec3& axis) {
    if (std::abs(axis.x) > 0.9) {
        return Handle::X;
    }
    if (std::abs(axis.y) > 0.9) {
        return Handle::Y;
    }
    if (std::abs(axis.z) > 0.9) {
        return Handle::Z;
    }
    return Handle::Screen;
}

bool axisHit(const Ray& ray, const glm::dvec3& center,
             const glm::dvec3& axis, double handle_size, Handle& handle,
             double& parameter) {
    if (handle_size <= 0.0 ||
        !HitTester::closestAxisParameter(ray, center, axis, parameter)) {
        return false;
    }
    const glm::dvec3 point = center + axis * parameter;
    if (rayPointDistance(ray, point) > handle_size * 0.15) {
        return false;
    }
    handle = handleForAxis(axis);
    return true;
}

bool planeHit(const Ray& ray, const glm::dvec3& center,
              const glm::dvec3& normal, double handle_size,
              glm::dvec3& point) {
    if (handle_size <= 0.0 ||
        !HitTester::intersectPlane(ray, center, normal, point)) {
        return false;
    }
    return glm::length(point - center) <= handle_size * 0.7;
}

bool screenHit(const Ray& ray, const glm::dvec3& center, double handle_size) {
    return handle_size > 0.0 &&
           rayPointDistance(ray, center) <= handle_size * 0.18;
}

}  // namespace

TranslateAxisDragger::TranslateAxisDragger(glm::dvec3 local_axis)
    : axis_(glm::normalize(local_axis)) {}

std::string_view TranslateAxisDragger::name() const noexcept {
    return "TranslateAxisDragger";
}

glm::dvec3 TranslateAxisDragger::axis() const noexcept { return axis_; }

void TranslateAxisDragger::setAxis(const glm::dvec3& axis) noexcept {
    axis_ = glm::normalize(axis);
}

Hit TranslateAxisDragger::hitTest(
    const PointerInfo& pointer, const scene::Transform& transform) const {
    const glm::dvec3 axis =
        glm::normalize(transform.rotation * axis_);
    Handle handle = Handle::None;
    double parameter = 0.0;
    if (!axisHit(pointer.ray, transform.translation, axis,
                 pointer.handle_size, handle, parameter)) {
        return {};
    }
    Hit hit;
    hit.handle = handle;
    hit.distance = rayPointDistance(
        pointer.ray, transform.translation + axis * parameter);
    return hit;
}

bool TranslateAxisDragger::begin(const PointerInfo& pointer,
                                 const scene::Transform& transform) {
    if (!hitTest(pointer, transform).valid()) {
        return false;
    }
    start_ = transform;
    world_axis_ = glm::normalize(start_.rotation * axis_);
    if (!HitTester::closestAxisParameter(
            pointer.ray, start_.translation, world_axis_,
            start_parameter_)) {
        return false;
    }
    handle_size_ = pointer.handle_size;
    last_translation_ = glm::dvec3(0.0);
    active_ = true;

    Translate1DCommand command;
    command.stage = MotionStage::Start;
    command.origin = start_.translation;
    command.axis = world_axis_;
    dispatch(command);
    return true;
}

bool TranslateAxisDragger::update(const PointerInfo& pointer) {
    if (!active_) {
        return false;
    }
    double parameter = 0.0;
    if (!HitTester::closestAxisParameter(
            pointer.ray, start_.translation, world_axis_, parameter)) {
        return false;
    }
    last_translation_ = world_axis_ * (parameter - start_parameter_);
    Translate1DCommand command;
    command.stage = MotionStage::Move;
    command.origin = start_.translation;
    command.axis = world_axis_;
    command.translation = last_translation_;
    dispatch(command);
    return true;
}

void TranslateAxisDragger::end() noexcept {
    if (active_) {
        Translate1DCommand command;
        command.stage = MotionStage::Finish;
        command.origin = start_.translation;
        command.axis = world_axis_;
        command.translation = last_translation_;
        dispatch(command);
    }
    active_ = false;
}

TranslatePlaneDragger::TranslatePlaneDragger(glm::dvec3 local_normal)
    : normal_(glm::normalize(local_normal)) {}

std::string_view TranslatePlaneDragger::name() const noexcept {
    return "TranslatePlaneDragger";
}

glm::dvec3 TranslatePlaneDragger::normal() const noexcept {
    return normal_;
}

void TranslatePlaneDragger::setNormal(const glm::dvec3& normal) noexcept {
    normal_ = glm::normalize(normal);
}

Hit TranslatePlaneDragger::hitTest(
    const PointerInfo& pointer, const scene::Transform& transform) const {
    const glm::dvec3 normal = glm::normalize(transform.rotation * normal_);
    glm::dvec3 point;
    if (!planeHit(pointer.ray, transform.translation, normal,
                  pointer.handle_size, point)) {
        return {};
    }
    Hit hit;
    hit.handle = Handle::Screen;
    hit.distance = glm::length(point - transform.translation);
    return hit;
}

bool TranslatePlaneDragger::begin(const PointerInfo& pointer,
                                  const scene::Transform& transform) {
    if (!hitTest(pointer, transform).valid()) {
        return false;
    }
    start_ = transform;
    world_normal_ = glm::normalize(start_.rotation * normal_);
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   world_normal_, start_point_)) {
        return false;
    }
    last_translation_ = glm::dvec3(0.0);
    active_ = true;

    Translate2DCommand command;
    command.stage = MotionStage::Start;
    command.origin = start_.translation;
    command.normal = world_normal_;
    dispatch(command);
    return true;
}

bool TranslatePlaneDragger::update(const PointerInfo& pointer) {
    if (!active_) {
        return false;
    }
    glm::dvec3 point;
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   world_normal_, point)) {
        return false;
    }
    last_translation_ = point - start_point_;
    Translate2DCommand command;
    command.stage = MotionStage::Move;
    command.origin = start_.translation;
    command.normal = world_normal_;
    command.translation = last_translation_;
    dispatch(command);
    return true;
}

void TranslatePlaneDragger::end() noexcept {
    if (active_) {
        Translate2DCommand command;
        command.stage = MotionStage::Finish;
        command.origin = start_.translation;
        command.normal = world_normal_;
        command.translation = last_translation_;
        dispatch(command);
    }
    active_ = false;
}

RotateRingDragger::RotateRingDragger(glm::dvec3 local_axis)
    : axis_(glm::normalize(local_axis)) {}

std::string_view RotateRingDragger::name() const noexcept {
    return "RotateRingDragger";
}

glm::dvec3 RotateRingDragger::axis() const noexcept { return axis_; }

void RotateRingDragger::setAxis(const glm::dvec3& axis) noexcept {
    axis_ = glm::normalize(axis);
}

Hit RotateRingDragger::hitTest(
    const PointerInfo& pointer, const scene::Transform& transform) const {
    const glm::dvec3 axis = glm::normalize(transform.rotation * axis_);
    glm::dvec3 point;
    if (pointer.handle_size <= 0.0 ||
        !HitTester::intersectPlane(pointer.ray, transform.translation, axis,
                                   point)) {
        return {};
    }
    const double radius = pointer.handle_size * 0.8;
    if (std::abs(glm::length(point - transform.translation) - radius) >
        pointer.handle_size * 0.12) {
        return {};
    }
    Hit hit;
    hit.handle = handleForAxis(axis);
    hit.distance = glm::length(point - transform.translation);
    return hit;
}

bool RotateRingDragger::begin(const PointerInfo& pointer,
                              const scene::Transform& transform) {
    if (!hitTest(pointer, transform).valid()) {
        return false;
    }
    start_ = transform;
    world_axis_ = glm::normalize(start_.rotation * axis_);
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   world_axis_, start_point_)) {
        return false;
    }
    handle_size_ = pointer.handle_size;
    last_rotation_ = glm::dquat(1.0, 0.0, 0.0, 0.0);
    active_ = true;

    Rotate3DCommand command;
    command.stage = MotionStage::Start;
    dispatch(command);
    return true;
}

bool RotateRingDragger::update(const PointerInfo& pointer) {
    if (!active_) {
        return false;
    }
    glm::dvec3 point;
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   world_axis_, point)) {
        return false;
    }
    glm::dvec3 a = start_point_ - start_.translation;
    glm::dvec3 b = point - start_.translation;
    if (glm::length(a) < 1e-8 || glm::length(b) < 1e-8) {
        return false;
    }
    a = glm::normalize(a);
    b = glm::normalize(b);
    const double angle = std::atan2(
        glm::dot(glm::cross(a, b), world_axis_), glm::dot(a, b));
    last_rotation_ = glm::angleAxis(angle, world_axis_);
    Rotate3DCommand command;
    command.stage = MotionStage::Move;
    command.rotation = last_rotation_;
    dispatch(command);
    return true;
}

void RotateRingDragger::end() noexcept {
    if (active_) {
        Rotate3DCommand command;
        command.stage = MotionStage::Finish;
        command.rotation = last_rotation_;
        dispatch(command);
    }
    active_ = false;
}

ScaleAxisDragger::ScaleAxisDragger(glm::dvec3 local_axis)
    : axis_(glm::normalize(local_axis)) {}

std::string_view ScaleAxisDragger::name() const noexcept {
    return "ScaleAxisDragger";
}

glm::dvec3 ScaleAxisDragger::axis() const noexcept { return axis_; }

void ScaleAxisDragger::setAxis(const glm::dvec3& axis) noexcept {
    axis_ = glm::normalize(axis);
}

Hit ScaleAxisDragger::hitTest(
    const PointerInfo& pointer, const scene::Transform& transform) const {
    const glm::dvec3 axis = glm::normalize(transform.rotation * axis_);
    Handle handle = Handle::None;
    double parameter = 0.0;
    if (!axisHit(pointer.ray, transform.translation, axis,
                 pointer.handle_size, handle, parameter)) {
        return {};
    }
    Hit hit;
    hit.handle = handle;
    hit.distance = rayPointDistance(
        pointer.ray, transform.translation + axis * parameter);
    return hit;
}

bool ScaleAxisDragger::begin(const PointerInfo& pointer,
                             const scene::Transform& transform) {
    if (!hitTest(pointer, transform).valid()) {
        return false;
    }
    start_ = transform;
    world_axis_ = glm::normalize(start_.rotation * axis_);
    if (!HitTester::closestAxisParameter(
            pointer.ray, start_.translation, world_axis_,
            start_parameter_)) {
        return false;
    }
    handle_size_ = pointer.handle_size;
    last_scale_ = 1.0;
    active_ = true;

    Scale1DCommand command;
    command.stage = MotionStage::Start;
    command.axis = world_axis_;
    command.center = start_.translation;
    dispatch(command);
    return true;
}

bool ScaleAxisDragger::update(const PointerInfo& pointer) {
    if (!active_) {
        return false;
    }
    double parameter = 0.0;
    if (!HitTester::closestAxisParameter(
            pointer.ray, start_.translation, world_axis_, parameter)) {
        return false;
    }
    const double amount =
        (parameter - start_parameter_) / std::max(handle_size_, 1e-8);
    last_scale_ = std::clamp(1.0 + amount, 0.05, 100.0);
    Scale1DCommand command;
    command.stage = MotionStage::Move;
    command.axis = world_axis_;
    command.center = start_.translation;
    command.scale = last_scale_;
    dispatch(command);
    return true;
}

void ScaleAxisDragger::end() noexcept {
    if (active_) {
        Scale1DCommand command;
        command.stage = MotionStage::Finish;
        command.axis = world_axis_;
        command.center = start_.translation;
        command.scale = last_scale_;
        dispatch(command);
    }
    active_ = false;
}

std::string_view UniformScaleDragger::name() const noexcept {
    return "UniformScaleDragger";
}

Hit UniformScaleDragger::hitTest(
    const PointerInfo& pointer, const scene::Transform& transform) const {
    if (!screenHit(pointer.ray, transform.translation,
                   pointer.handle_size)) {
        return {};
    }
    Hit hit;
    hit.handle = Handle::Screen;
    hit.distance = rayPointDistance(pointer.ray, transform.translation);
    return hit;
}

bool UniformScaleDragger::begin(const PointerInfo& pointer,
                                const scene::Transform& transform) {
    if (!hitTest(pointer, transform).valid()) {
        return false;
    }
    start_ = transform;
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   -pointer.ray.direction, start_point_)) {
        return false;
    }
    start_distance_ = glm::length(start_point_ - start_.translation);
    if (start_distance_ < 1e-6) {
        start_distance_ = 1.0;
    }
    last_scale_ = 1.0;
    active_ = true;

    ScaleUniformCommand command;
    command.stage = MotionStage::Start;
    command.center = start_.translation;
    dispatch(command);
    return true;
}

bool UniformScaleDragger::update(const PointerInfo& pointer) {
    if (!active_) {
        return false;
    }
    glm::dvec3 point;
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   -pointer.ray.direction, point)) {
        return false;
    }
    const double distance = glm::length(point - start_.translation);
    last_scale_ = std::clamp(distance / start_distance_, 0.05, 100.0);
    ScaleUniformCommand command;
    command.stage = MotionStage::Move;
    command.center = start_.translation;
    command.scale = last_scale_;
    dispatch(command);
    return true;
}

void UniformScaleDragger::end() noexcept {
    if (active_) {
        ScaleUniformCommand command;
        command.stage = MotionStage::Finish;
        command.center = start_.translation;
        command.scale = last_scale_;
        dispatch(command);
    }
    active_ = false;
}

std::string_view FreeTranslateDragger::name() const noexcept {
    return "FreeTranslateDragger";
}

Hit FreeTranslateDragger::hitTest(
    const PointerInfo& pointer, const scene::Transform& transform) const {
    if (!screenHit(pointer.ray, transform.translation,
                   pointer.handle_size)) {
        return {};
    }
    Hit hit;
    hit.handle = Handle::Screen;
    hit.distance = rayPointDistance(pointer.ray, transform.translation);
    return hit;
}

bool FreeTranslateDragger::begin(const PointerInfo& pointer,
                                 const scene::Transform& transform) {
    if (!hitTest(pointer, transform).valid()) {
        return false;
    }
    start_ = transform;
    plane_normal_ = -pointer.ray.direction;
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   plane_normal_, start_point_)) {
        return false;
    }
    last_translation_ = glm::dvec3(0.0);
    active_ = true;

    Translate2DCommand command;
    command.stage = MotionStage::Start;
    command.origin = start_.translation;
    command.normal = plane_normal_;
    dispatch(command);
    return true;
}

bool FreeTranslateDragger::update(const PointerInfo& pointer) {
    if (!active_) {
        return false;
    }
    glm::dvec3 point;
    if (!HitTester::intersectPlane(pointer.ray, start_.translation,
                                   plane_normal_, point)) {
        return false;
    }
    last_translation_ = point - start_point_;
    Translate2DCommand command;
    command.stage = MotionStage::Move;
    command.origin = start_.translation;
    command.normal = plane_normal_;
    command.translation = last_translation_;
    dispatch(command);
    return true;
}

void FreeTranslateDragger::end() noexcept {
    if (active_) {
        Translate2DCommand command;
        command.stage = MotionStage::Finish;
        command.origin = start_.translation;
        command.normal = plane_normal_;
        command.translation = last_translation_;
        dispatch(command);
    }
    active_ = false;
}

}  // namespace loom::manipulator

