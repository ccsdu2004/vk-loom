#pragma once

#include <loom/Camera.h>
#include <loom_ext/scene/Scene.h>

#include <loom_ext/Export.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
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

LOOM_MANIPULATOR_API inline Ray rayFromScreen(const Camera& camera, glm::dvec2 screen,
                         glm::dvec2 viewport) {
    if (viewport.x <= 0.0 || viewport.y <= 0.0) {
        return {};
    }
    const glm::dvec2 ndc(
        (screen.x / viewport.x) * 2.0 - 1.0,
        1.0 - (screen.y / viewport.y) * 2.0);
    const glm::dmat4 inverse = glm::inverse(camera.viewProjection());
    const glm::dvec4 near_point = inverse * glm::dvec4(ndc, 0.0, 1.0);
    const glm::dvec4 far_point = inverse * glm::dvec4(ndc, 1.0, 1.0);
    const glm::dvec3 near_world = glm::dvec3(near_point) / near_point.w;
    const glm::dvec3 far_world = glm::dvec3(far_point) / far_point.w;
    return Ray{near_world, glm::normalize(far_world - near_world)};
}

class LOOM_MANIPULATOR_API Manipulator {
public:
    Kind kind() const noexcept { return kind_; }
    Handle handle() const noexcept { return active_; }
    bool dragging() const noexcept { return active_ != Handle::None; }

    void setKind(Kind kind) noexcept { kind_ = kind; }

    Hit hitTest(const Ray& ray, const scene::Transform& transform,
                double handle_size) const {
        Hit best;
        if (handle_size <= 0.0) {
            return best;
        }
        const auto consider = [&](Handle handle, double distance,
                                  double threshold) {
            if (distance <= threshold && distance < best.distance) {
                best.handle = handle;
                best.distance = distance;
            }
        };

        const glm::dquat rotation = glm::normalize(transform.rotation);
        const glm::dvec3 center = transform.translation;

        if (kind_ == Kind::Universal || kind_ == Kind::UniformScale) {
            consider(Handle::Screen, pointDistance(ray, center),
                     handle_size * 0.18);
            return best;
        }

        if (kind_ == Kind::Translate) {
            consider(Handle::XY,
                     planeHandleDistance(ray, center, glm::dvec3(0, 0, 1),
                                         rotation, handle_size, Handle::XY),
                     handle_size * 0.10);
            consider(Handle::YZ,
                     planeHandleDistance(ray, center, glm::dvec3(1, 0, 0),
                                         rotation, handle_size, Handle::YZ),
                     handle_size * 0.10);
            consider(Handle::ZX,
                     planeHandleDistance(ray, center, glm::dvec3(0, 1, 0),
                                         rotation, handle_size, Handle::ZX),
                     handle_size * 0.10);
        } else if (kind_ == Kind::Rotate) {
            consider(Handle::X,
                     ringDistance(ray, center, glm::dvec3(1, 0, 0),
                                  rotation, handle_size),
                     handle_size * 0.12);
            consider(Handle::Y,
                     ringDistance(ray, center, glm::dvec3(0, 1, 0),
                                  rotation, handle_size),
                     handle_size * 0.12);
            consider(Handle::Z,
                     ringDistance(ray, center, glm::dvec3(0, 0, 1),
                                  rotation, handle_size),
                     handle_size * 0.12);
        }

        if (kind_ != Kind::Rotate) {
            consider(Handle::X,
                     axisDistance(ray, center, axis(Handle::X, rotation),
                                  handle_size),
                     handle_size * 0.12);
            consider(Handle::Y,
                     axisDistance(ray, center, axis(Handle::Y, rotation),
                                  handle_size),
                     handle_size * 0.12);
            consider(Handle::Z,
                     axisDistance(ray, center, axis(Handle::Z, rotation),
                                  handle_size),
                     handle_size * 0.12);
        }
        return best;
    }

    bool begin(const Ray& ray, const scene::Transform& transform,
               double handle_size) {
        const Hit hit = hitTest(ray, transform, handle_size);
        if (!hit.valid()) {
            return false;
        }
        active_ = hit.handle;
        start_transform_ = transform;
        handle_size_ = handle_size;
        if (kind_ == Kind::Rotate) {
            const glm::dvec3 normal =
                axis(active_, glm::normalize(transform.rotation));
            glm::dvec3 hit;
            start_point_ = intersectPlane(ray, transform.translation,
                                          normal, hit)
                               ? hit
                               : transform.translation;
        } else {
            start_point_ = pointOnHandle(ray, start_transform_, active_,
                                         handle_size_);
        }
        return true;
    }

    TransformDelta update(const Ray& ray) const {
        TransformDelta delta;
        if (active_ == Handle::None) {
            return delta;
        }
        const glm::dquat rotation = glm::normalize(start_transform_.rotation);
        const glm::dvec3 center = start_transform_.translation;

        switch (kind_) {
            case Kind::Translate: {
                const glm::dvec3 point =
                    pointOnHandle(ray, start_transform_, active_, handle_size_);
                delta.translation = point - start_point_;
                break;
            }
            case Kind::Rotate: {
                const glm::dvec3 normal = axis(active_, rotation);
                glm::dvec3 point;
                if (!intersectPlane(ray, center, normal, point)) {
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
                delta.rotation = glm::angleAxis(
                    static_cast<double>(angle), normal);
                break;
            }
            case Kind::Universal: {
                const glm::dvec3 point =
                    pointOnHandle(ray, start_transform_, Handle::Screen,
                                  handle_size_);
                delta.translation = point - start_point_;
                break;
            }
            case Kind::UniformScale: {
                const glm::dvec3 point =
                    pointOnHandle(ray, start_transform_, Handle::Screen,
                                  handle_size_);
                const double start_length =
                    glm::length(start_point_ - center);
                const double current_length = glm::length(point - center);
                const double factor = start_length > 1e-8
                    ? std::clamp(current_length / start_length, 0.05, 100.0)
                    : 1.0;
                delta.scale = glm::dvec3(factor);
                break;
            }
            case Kind::Scale: {
                const glm::dvec3 axis_vector = axis(active_, rotation);
                const glm::dvec3 point =
                    pointOnHandle(ray, start_transform_, active_, handle_size_);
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

    void end() noexcept { active_ = Handle::None; }

private:
    static glm::dvec3 axis(Handle handle, const glm::dquat& rotation) {
        glm::dvec3 local(0.0);
        switch (handle) {
            case Handle::X:
                local = glm::dvec3(1.0, 0.0, 0.0);
                break;
            case Handle::Y:
                local = glm::dvec3(0.0, 1.0, 0.0);
                break;
            case Handle::Z:
                local = glm::dvec3(0.0, 0.0, 1.0);
                break;
            default:
                return glm::dvec3(0.0);
        }
        return glm::normalize(rotation * local);
    }

    static bool intersectPlane(const Ray& ray, const glm::dvec3& point,
                               const glm::dvec3& normal, glm::dvec3& hit) {
        const double denominator = glm::dot(ray.direction, normal);
        if (std::abs(denominator) < 1e-8) {
            return false;
        }
        const double t = glm::dot(point - ray.origin, normal) / denominator;
        if (t < 0.0) {
            return false;
        }
        hit = ray.origin + ray.direction * t;
        return true;
    }

    static double pointDistance(const Ray& ray, const glm::dvec3& point) {
        const glm::dvec3 to_point = point - ray.origin;
        const double projection = glm::dot(to_point, ray.direction);
        if (projection < 0.0) {
            return std::numeric_limits<double>::infinity();
        }
        return glm::length(to_point - ray.direction * projection);
    }

    static double axisDistance(const Ray& ray, const glm::dvec3& center,
                               const glm::dvec3& axis, double handle_size) {
        double parameter = 0.0;
        if (!closestAxisParameter(ray, center, axis, parameter)) {
            return std::numeric_limits<double>::infinity();
        }
        const double clamped =
            std::clamp(parameter, 0.0, handle_size);
        const glm::dvec3 point = center + axis * clamped;
        const glm::dvec3 to_point = point - ray.origin;
        const double projection = glm::dot(to_point, ray.direction);
        if (projection < 0.0) {
            return std::numeric_limits<double>::infinity();
        }
        return glm::length(to_point - ray.direction * projection);
    }

    static double ringDistance(const Ray& ray, const glm::dvec3& center,
                               const glm::dvec3& axis, const glm::dquat& rotation,
                               double handle_size) {
        const glm::dvec3 normal = glm::normalize(rotation * axis);
        glm::dvec3 hit;
        if (!intersectPlane(ray, center, normal, hit)) {
            return std::numeric_limits<double>::infinity();
        }
        const double radius = handle_size * 0.8;
        return std::abs(glm::length(hit - center) - radius);
    }

    static double planeHandleDistance(const Ray& ray, const glm::dvec3& center,
                                      const glm::dvec3& local_normal,
                                      const glm::dquat& rotation,
                                      double handle_size, Handle handle) {
        const glm::dvec3 normal = glm::normalize(rotation * local_normal);
        glm::dvec3 hit;
        if (!intersectPlane(ray, center, normal, hit)) {
            return std::numeric_limits<double>::infinity();
        }
        const glm::dvec3 axes[2] = {
            axis(handle == Handle::XY
                     ? Handle::X
                     : (handle == Handle::YZ ? Handle::Y : Handle::Z),
                 rotation),
            axis(handle == Handle::XY
                     ? Handle::Y
                     : (handle == Handle::YZ ? Handle::Z : Handle::X),
                 rotation)};
        const glm::dvec3 relative = hit - center;
        const double x = glm::dot(relative, axes[0]);
        const double z = glm::dot(relative, axes[1]);
        const double min = handle_size * 0.15;
        const double max = handle_size * 0.35;
        if (x < min || x > max || z < min || z > max) {
            return std::numeric_limits<double>::infinity();
        }
        return std::abs(x - min) + std::abs(z - min);
    }

    static bool closestAxisParameter(const Ray& ray, const glm::dvec3& origin,
                                     const glm::dvec3& axis, double& parameter) {
        const glm::dvec3 u = glm::normalize(axis);
        const glm::dvec3 v = glm::normalize(ray.direction);
        const glm::dvec3 r = origin - ray.origin;
        const double a = 1.0;
        const double b = glm::dot(u, v);
        const double c = 1.0;
        const double d = glm::dot(u, r);
        const double e = glm::dot(v, r);
        const double denominator = a * c - b * b;
        if (std::abs(denominator) < 1e-8) {
            return false;
        }
        parameter = (b * e - c * d) / denominator;
        return true;
    }

    static glm::dvec3 pointOnHandle(const Ray& ray,
                                    const scene::Transform& transform,
                                    Handle handle, double handle_size) {
        const glm::dquat rotation = glm::normalize(transform.rotation);
        const glm::dvec3 center = transform.translation;
        if (handle == Handle::XY || handle == Handle::YZ ||
            handle == Handle::ZX) {
            const glm::dvec3 normal = axis(
                handle == Handle::XY ? Handle::Z
                                     : (handle == Handle::YZ ? Handle::X
                                                             : Handle::Y),
                rotation);
            glm::dvec3 hit;
            return intersectPlane(ray, center, normal, hit) ? hit : center;
        }
        if (handle == Handle::None) {
            return center;
        }
        if (handle == Handle::Screen) {
            glm::dvec3 hit;
            return intersectPlane(ray, center, -ray.direction, hit) ? hit
                                                                    : center;
        }
        const glm::dvec3 axis_vector = axis(handle, rotation);
        double parameter = 0.0;
        if (!closestAxisParameter(ray, center, axis_vector, parameter)) {
            return center;
        }
        return center + axis_vector * std::clamp(parameter, 0.0, handle_size);
    }

    Kind kind_ = Kind::Translate;
    Handle active_ = Handle::None;
    scene::Transform start_transform_{};
    glm::dvec3 start_point_{0.0};
    double handle_size_ = 1.0;
};

LOOM_MANIPULATOR_API inline void applyDelta(scene::Transform& transform,
                       const TransformDelta& delta) {
    transform.translation += delta.translation;
    transform.rotation = glm::normalize(delta.rotation * transform.rotation);
    transform.scale *= delta.scale;
}

}  // namespace loom::manipulator
