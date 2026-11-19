#include <loom_ext/manipulator/HitTester.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace loom::manipulator {
namespace {

double pointDistance(const Ray& ray, const glm::dvec3& point) {
    const glm::dvec3 to_point = point - ray.origin;
    const double projection = glm::dot(to_point, ray.direction);
    if (projection < 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    return glm::length(to_point - ray.direction * projection);
}

double axisDistance(const Ray& ray, const glm::dvec3& center,
                    const glm::dvec3& axis, double handle_size) {
    double parameter = 0.0;
    if (!HitTester::closestAxisParameter(ray, center, axis, parameter)) {
        return std::numeric_limits<double>::infinity();
    }
    const double clamped = std::clamp(parameter, 0.0, handle_size);
    const glm::dvec3 point = center + axis * clamped;
    const glm::dvec3 to_point = point - ray.origin;
    const double projection = glm::dot(to_point, ray.direction);
    if (projection < 0.0) {
        return std::numeric_limits<double>::infinity();
    }
    return glm::length(to_point - ray.direction * projection);
}

double ringDistance(const Ray& ray, const glm::dvec3& center,
                    const glm::dvec3& axis, const glm::dquat& rotation,
                    double handle_size) {
    const glm::dvec3 normal = glm::normalize(rotation * axis);
    glm::dvec3 hit;
    if (!HitTester::intersectPlane(ray, center, normal, hit)) {
        return std::numeric_limits<double>::infinity();
    }
    const double radius = handle_size * 0.8;
    return std::abs(glm::length(hit - center) - radius);
}

double planeHandleDistance(const Ray& ray, const glm::dvec3& center,
                           const glm::dvec3& local_normal,
                           const glm::dquat& rotation, double handle_size,
                           Handle handle) {
    const glm::dvec3 normal = glm::normalize(rotation * local_normal);
    glm::dvec3 hit;
    if (!HitTester::intersectPlane(ray, center, normal, hit)) {
        return std::numeric_limits<double>::infinity();
    }
    const glm::dvec3 axes[2] = {
        HitTester::axis(handle == Handle::XY
                            ? Handle::X
                            : (handle == Handle::YZ ? Handle::Y : Handle::Z),
                        rotation),
        HitTester::axis(handle == Handle::XY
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

}  // namespace

glm::dvec3 HitTester::axis(Handle handle, const glm::dquat& rotation) {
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

bool HitTester::intersectPlane(const Ray& ray, const glm::dvec3& point,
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

bool HitTester::closestAxisParameter(const Ray& ray, const glm::dvec3& origin,
                                     const glm::dvec3& axis,
                                     double& parameter) {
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

glm::dvec3 HitTester::pointOnHandle(const Ray& ray,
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

Hit HitTester::test(const Ray& ray, const scene::Transform& transform,
                    Kind kind, double handle_size) {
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

    if (kind == Kind::Universal || kind == Kind::UniformScale) {
        consider(Handle::Screen, pointDistance(ray, center),
                 handle_size * 0.18);
        return best;
    }

    if (kind == Kind::Translate) {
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
    } else if (kind == Kind::Rotate) {
        consider(Handle::X,
                 ringDistance(ray, center, glm::dvec3(1, 0, 0), rotation,
                              handle_size),
                 handle_size * 0.12);
        consider(Handle::Y,
                 ringDistance(ray, center, glm::dvec3(0, 1, 0), rotation,
                              handle_size),
                 handle_size * 0.12);
        consider(Handle::Z,
                 ringDistance(ray, center, glm::dvec3(0, 0, 1), rotation,
                              handle_size),
                 handle_size * 0.12);
    }

    if (kind != Kind::Rotate) {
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

}  // namespace loom::manipulator
