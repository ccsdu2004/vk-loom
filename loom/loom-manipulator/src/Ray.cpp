#include <loom_ext/manipulator/Ray.h>

#include <glm/gtc/matrix_transform.hpp>

namespace loom::manipulator {

Ray rayFromScreen(const Camera& camera, glm::dvec2 screen,
                  glm::dvec2 viewport) {
    if (viewport.x <= 0.0 || viewport.y <= 0.0) {
        return {};
    }
    const glm::dvec2 ndc((screen.x / viewport.x) * 2.0 - 1.0,
                         1.0 - (screen.y / viewport.y) * 2.0);
    const glm::dmat4 inverse = glm::inverse(camera.viewProjection());
    const glm::dvec4 near_point = inverse * glm::dvec4(ndc, 0.0, 1.0);
    const glm::dvec4 far_point = inverse * glm::dvec4(ndc, 1.0, 1.0);
    const glm::dvec3 near_world = glm::dvec3(near_point) / near_point.w;
    const glm::dvec3 far_world = glm::dvec3(far_point) / far_point.w;
    return Ray{near_world, glm::normalize(far_world - near_world)};
}

}  // namespace loom::manipulator

