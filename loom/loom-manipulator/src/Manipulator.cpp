#include <loom_ext/manipulator/Manipulator.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace loom::manipulator {
namespace {

glm::dvec3 normalizeOr(const glm::dvec3& value,
                       const glm::dvec3& fallback) {
    const double length = glm::length(value);
    return length > 0.000001 ? value / length : fallback;
}

class DragMode final : public ManipulatorMode {
public:
    explicit DragMode(Kind kind) : kind_(kind) {}

    Kind kind() const noexcept override { return kind_; }

    Hit hitTest(const Ray& ray, const scene::Transform& transform,
                double handle_size) const override {
        return HitTester::test(ray, transform, kind_, handle_size);
    }

    bool begin(const Ray& ray, const scene::Transform& transform,
               double handle_size) override {
        return drag_.begin(ray, transform, kind_, handle_size);
    }

    TransformDelta update(const Ray& ray) const override {
        return drag_.update(ray);
    }

    void end() noexcept override { drag_.end(); }

private:
    Kind           kind_;
    DragController drag_;
};

class FreeMode final : public ManipulatorMode {
public:
    Kind kind() const noexcept override { return Kind::Free; }

    Hit hitTest(const Ray& ray, const scene::Transform& transform,
                double handle_size) const override {
        return HitTester::test(ray, transform, Kind::Universal, handle_size);
    }

    bool begin(const Ray& ray, const scene::Transform& transform,
               double handle_size) override {
        return drag_.begin(ray, transform, Kind::Universal, handle_size);
    }

    TransformDelta update(const Ray& ray) const override {
        return drag_.update(ray);
    }

    void end() noexcept override { drag_.end(); }

private:
    DragController drag_;
};

class LinearMode final : public ManipulatorMode {
public:
    explicit LinearMode(glm::dvec3 axis)
        : axis_(normalizeOr(axis, glm::dvec3(1.0, 0.0, 0.0))) {}

    Kind kind() const noexcept override { return Kind::Linear; }

    Hit hitTest(const Ray& ray, const scene::Transform& transform,
                double handle_size) const override {
        Hit result;
        double parameter = 0.0;
        if (!HitTester::closestAxisParameter(ray, transform.translation,
                                             axis_, parameter)) {
            return result;
        }
        const glm::dvec3 point =
            transform.translation + axis_ * parameter;
        const glm::dvec3 to_point = point - ray.origin;
        const double projection = glm::dot(to_point, ray.direction);
        if (projection < 0.0) {
            return result;
        }
        const double distance =
            glm::length(to_point - ray.direction * projection);
        if (distance <= handle_size * 0.15) {
            result.handle = Handle::Screen;
            result.distance = distance;
        }
        return result;
    }

    bool begin(const Ray& ray, const scene::Transform& transform,
               double handle_size) override {
        if (!HitTester::closestAxisParameter(ray, transform.translation,
                                             axis_, start_parameter_)) {
            return false;
        }
        start_transform_ = transform;
        active_ = true;
        return true;
    }

    TransformDelta update(const Ray& ray) const override {
        TransformDelta delta;
        if (!active_) {
            return delta;
        }
        double parameter = 0.0;
        if (HitTester::closestAxisParameter(ray, start_transform_.translation,
                                            axis_, parameter)) {
            delta.translation = axis_ * (parameter - start_parameter_);
        }
        return delta;
    }

    void end() noexcept override { active_ = false; }

private:
    glm::dvec3       axis_;
    scene::Transform start_transform_{};
    double           start_parameter_ = 0.0;
    bool             active_ = false;
};

bool handleAllowed(Kind kind, Handle handle, DofMask mask) {
    if (handle == Handle::None) {
        return false;
    }
    if (kind == Kind::Rotate) {
        switch (handle) {
            case Handle::X:
                return (mask & Dof::RotationX) != 0;
            case Handle::Y:
                return (mask & Dof::RotationY) != 0;
            case Handle::Z:
                return (mask & Dof::RotationZ) != 0;
            default:
                return true;
        }
    }
    if (kind == Kind::Scale) {
        switch (handle) {
            case Handle::X:
                return (mask & Dof::ScaleX) != 0;
            case Handle::Y:
                return (mask & Dof::ScaleY) != 0;
            case Handle::Z:
                return (mask & Dof::ScaleZ) != 0;
            default:
                return true;
        }
    }
    if (kind == Kind::UniformScale) {
        return (mask & Dof::Scale) != 0;
    }
    if (kind == Kind::Free || kind == Kind::Linear ||
        kind == Kind::Universal) {
        return (mask & Dof::Translation) != 0;
    }
    switch (handle) {
        case Handle::X:
            return (mask & Dof::TranslationX) != 0;
        case Handle::Y:
            return (mask & Dof::TranslationY) != 0;
        case Handle::Z:
            return (mask & Dof::TranslationZ) != 0;
        case Handle::XY:
            return (mask & Dof::TranslationX) != 0 &&
                   (mask & Dof::TranslationY) != 0;
        case Handle::YZ:
            return (mask & Dof::TranslationY) != 0 &&
                   (mask & Dof::TranslationZ) != 0;
        case Handle::ZX:
            return (mask & Dof::TranslationZ) != 0 &&
                   (mask & Dof::TranslationX) != 0;
        case Handle::Screen:
            return (mask & Dof::Translation) != 0;
        case Handle::None:
            return false;
    }
    return false;
}

void maskDelta(TransformDelta& delta, DofMask mask) {
    if ((mask & Dof::TranslationX) == 0) {
        delta.translation.x = 0.0;
    }
    if ((mask & Dof::TranslationY) == 0) {
        delta.translation.y = 0.0;
    }
    if ((mask & Dof::TranslationZ) == 0) {
        delta.translation.z = 0.0;
    }
    if ((mask & Dof::ScaleX) == 0) {
        delta.scale.x = 1.0;
    }
    if ((mask & Dof::ScaleY) == 0) {
        delta.scale.y = 1.0;
    }
    if ((mask & Dof::ScaleZ) == 0) {
        delta.scale.z = 1.0;
    }

    const double w = std::clamp(delta.rotation.w, -1.0, 1.0);
    const double angle = 2.0 * std::acos(w);
    if (angle < 0.000001) {
        return;
    }
    const double sine = std::sqrt(std::max(0.0, 1.0 - w * w));
    if (sine < 0.000001) {
        return;
    }
    const glm::dvec3 axis =
        glm::dvec3(delta.rotation.x, delta.rotation.y, delta.rotation.z) /
        sine;
    const bool locked =
        (std::abs(axis.x) > 0.9 && (mask & Dof::RotationX) == 0) ||
        (std::abs(axis.y) > 0.9 && (mask & Dof::RotationY) == 0) ||
        (std::abs(axis.z) > 0.9 && (mask & Dof::RotationZ) == 0);
    if (locked) {
        delta.rotation = glm::dquat(1.0, 0.0, 0.0, 0.0);
    }
}

}  // namespace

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

ManipulatorMode::~ManipulatorMode() = default;

Manipulator::Manipulator()
    : mode_(std::make_unique<DragMode>(Kind::Translate)) {}

Manipulator::~Manipulator() = default;
Manipulator::Manipulator(Manipulator&&) noexcept = default;
Manipulator& Manipulator::operator=(Manipulator&&) noexcept = default;

Kind Manipulator::kind() const noexcept { return kind_; }

const ManipulatorMode* Manipulator::mode() const noexcept {
    return mode_.get();
}

Handle Manipulator::handle() const noexcept { return active_handle_; }

bool Manipulator::dragging() const noexcept {
    return active_handle_ != Handle::None;
}

void Manipulator::setKind(Kind kind) {
    kind_ = kind;
    active_handle_ = Handle::None;
    switch (kind) {
        case Kind::Free:
            mode_ = std::make_unique<FreeMode>();
            break;
        case Kind::Linear:
            mode_ = std::make_unique<LinearMode>(linear_axis_);
            break;
        case Kind::Custom:
            break;
        case Kind::Translate:
        case Kind::Rotate:
        case Kind::Scale:
        case Kind::Universal:
        case Kind::UniformScale:
            mode_ = std::make_unique<DragMode>(kind);
            break;
    }
}

void Manipulator::setMode(std::unique_ptr<ManipulatorMode> mode) {
    if (!mode) {
        return;
    }
    kind_ = mode->kind();
    mode_ = std::move(mode);
    active_handle_ = Handle::None;
}

void Manipulator::setDofMask(DofMask mask) noexcept { dof_mask_ = mask; }

DofMask Manipulator::dofMask() const noexcept { return dof_mask_; }

void Manipulator::setLinearAxis(const glm::dvec3& axis) noexcept {
    linear_axis_ = normalizeOr(axis, glm::dvec3(1.0, 0.0, 0.0));
    if (kind_ == Kind::Linear) {
        mode_ = std::make_unique<LinearMode>(linear_axis_);
    }
}

glm::dvec3 Manipulator::linearAxis() const noexcept { return linear_axis_; }

Hit Manipulator::hitTest(const Ray& ray, const scene::Transform& transform,
                         double handle_size) const {
    if (mode_ == nullptr) {
        return {};
    }
    Hit hit = mode_->hitTest(ray, transform, handle_size);
    if (!handleAllowed(kind_, hit.handle, dof_mask_)) {
        return {};
    }
    return hit;
}

bool Manipulator::begin(const Ray& ray, const scene::Transform& transform,
                        double handle_size) {
    if (mode_ == nullptr) {
        return false;
    }
    const Hit hit = mode_->hitTest(ray, transform, handle_size);
    if (!hit.valid() || !handleAllowed(kind_, hit.handle, dof_mask_)) {
        active_handle_ = Handle::None;
        return false;
    }
    if (!mode_->begin(ray, transform, handle_size)) {
        active_handle_ = Handle::None;
        return false;
    }
    active_handle_ = hit.handle;
    return true;
}

TransformDelta Manipulator::update(const Ray& ray) const {
    if (mode_ == nullptr) {
        return {};
    }
    TransformDelta delta = mode_->update(ray);
    maskDelta(delta, dof_mask_);
    return delta;
}

void Manipulator::end() noexcept {
    if (mode_ != nullptr) {
        mode_->end();
    }
    active_handle_ = Handle::None;
}

void applyDelta(scene::Transform& transform, const TransformDelta& delta) {
    transform.translation += delta.translation;
    transform.rotation = glm::normalize(delta.rotation * transform.rotation);
    transform.scale *= delta.scale;
}

}  // namespace loom::manipulator
