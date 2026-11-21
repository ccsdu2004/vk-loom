#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>
#include <loom_ext/scene/Scene.h>

#include <glm/gtc/quaternion.hpp>

namespace loom::manipulator {

// Pure ray / handle intersection helpers. Stateless so callers can hit-test
// without owning a Manipulator.
class LOOM_MANIPULATOR_API HitTester {
public:
    static Hit test(const Ray& ray, const scene::Transform& transform,
                    Kind kind, double handle_size);

    static glm::dvec3 axis(Handle handle, const glm::dquat& rotation);

    static bool intersectPlane(const Ray& ray, const glm::dvec3& point,
                               const glm::dvec3& normal, glm::dvec3& hit);

    static bool closestAxisParameter(const Ray& ray, const glm::dvec3& origin,
                                     const glm::dvec3& axis,
                                     double& parameter);

    static glm::dvec3 pointOnHandle(const Ray& ray,
                                    const scene::Transform& transform,
                                    Handle handle, double handle_size);
};

}  // namespace loom::manipulator
