#include <loom_ext/manipulator/DragController.h>

#include <loom_ext/manipulator/HitTester.h>

#include <algorithm>
#include <cmath>

namespace loom::manipulator {

bool DragController::begin(const Ray& ray, const scene::Transform& transform,
                           Kind kind, double handle_size) {
    const Hit hit = HitTester::test(ray, transform, kind, handle_size);
    if (!hit.valid()) {
        return false;
    }
    kind_ = kind;
    active_ = hit.handle;
    start_transform_ = transform;
    handle_size_ = handle_size;
    if (kind_ == Kind::Rotate) {
        const glm::dvec3 normal =
            HitTester::axis(active_, glm::normalize(transform.rotation));
        glm::dvec3 hit_point;
        start_point_ = HitTester::intersectPlane(
                           ray, transform.translation, normal, hit_point)
                           ? hit_point
                           : transform.translation;
    } else {
        start_point_ = HitTester::pointOnHandle(ray, start_transform_,
                                                active_, handle_size_);
    }
    return true;
}

TransformDelta DragController::update(const Ray& ray) const {
    TransformDelta delta;
    if (active_ == Handle::None) {
        return delta;
    }
    const glm::dquat rotation = glm::normalize(start_transform_.rotation);
    const glm::dvec3 center = start_transform_.translation;

    switch (kind_) {
        case Kind::Translate: {
            const glm::dvec3 point = HitTester::pointOnHandle(
                ray, start_transform_, active_, handle_size_);
            delta.translation = point - start_point_;
            break;
        }
        case Kind::Rotate: {
            const glm::dvec3 normal = HitTester::axis(active_, rotation);
            glm::dvec3 point;
            if (!HitTester::intersectPlane(ray, center, normal, point)) {
                break;
            }
            glm::dvec3 a = start_point_ - center;
            glm::dvec3 b = point - center;
            if (glm::length(a) < 1e-8 || glm::length(b) < 1e-8) {
                break;
            }
            a = glm::normalize(a);
            b = glm::normalize(b);
            const double angle = std::atan2(
                glm::dot(glm::cross(a, b), normal), glm::dot(a, b));
            delta.rotation =
                glm::angleAxis(static_cast<double>(angle), normal);
            break;
        }
        case Kind::Universal: {
            const glm::dvec3 point = HitTester::pointOnHandle(
                ray, start_transform_, Handle::Screen, handle_size_);
            delta.translation = point - start_point_;
            break;
        }
        case Kind::UniformScale: {
            const glm::dvec3 point = HitTester::pointOnHandle(
                ray, start_transform_, Handle::Screen, handle_size_);
            const double start_length = glm::length(start_point_ - center);
            const double current_length = glm::length(point - center);
            const double factor =
                start_length > 1e-8
                    ? std::clamp(current_length / start_length, 0.05, 100.0)
                    : 1.0;
            delta.scale = glm::dvec3(factor);
            break;
        }
        case Kind::Scale: {
            const glm::dvec3 axis_vector =
                HitTester::axis(active_, rotation);
            const glm::dvec3 point = HitTester::pointOnHandle(
                ray, start_transform_, active_, handle_size_);
            const double amount =
                glm::dot(point - start_point_, axis_vector) /
                std::max(handle_size_, 1e-8);
            const double factor = std::clamp(1.0 + amount, 0.05, 100.0);
            delta.scale = glm::dvec3(1.0);
            if (active_ == Handle::X) {
                delta.scale.x = factor;
            } else if (active_ == Handle::Y) {
                delta.scale.y = factor;
            } else if (active_ == Handle::Z) {
                delta.scale.z = factor;
            }
            break;
        }
    }
    return delta;
}

void DragController::end() noexcept { active_ = Handle::None; }

}  // namespace loom::manipulator
