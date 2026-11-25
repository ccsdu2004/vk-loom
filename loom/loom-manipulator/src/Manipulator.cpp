#include <loom_ext/manipulator/Manipulator.h>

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

Kind Manipulator::kind() const noexcept { return kind_; }

Handle Manipulator::handle() const noexcept { return drag_.handle(); }

bool Manipulator::dragging() const noexcept { return drag_.dragging(); }

void Manipulator::setKind(Kind kind) noexcept {
    kind_ = kind;
    drag_.end();
}

Hit Manipulator::hitTest(const Ray& ray, const scene::Transform& transform,
                         double handle_size) const {
    return HitTester::test(ray, transform, kind_, handle_size);
}

bool Manipulator::begin(const Ray& ray, const scene::Transform& transform,
                        double handle_size) {
    drag_.end();
    return drag_.begin(ray, transform, kind_, handle_size);
}

TransformDelta Manipulator::update(const Ray& ray) const {
    return drag_.update(ray);
}

void Manipulator::end() noexcept { drag_.end(); }

void applyDelta(scene::Transform& transform, const TransformDelta& delta) {
    transform.translation += delta.translation;
    transform.rotation = glm::normalize(delta.rotation * transform.rotation);
    transform.scale *= delta.scale;
}

}  // namespace loom::manipulator
