#pragma once

#include <loom/Camera.h>
#include <loom_ext/Export.h>
#include <loom_ext/manipulator/DragController.h>
#include <loom_ext/manipulator/HitTester.h>
#include <loom_ext/manipulator/ManipulatorMode.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>
#include <loom_ext/scene/Scene.h>

#include <memory>

namespace loom::manipulator {

LOOM_MANIPULATOR_API Ray rayFromScreen(const Camera& camera,
                                       glm::dvec2 screen,
                                       glm::dvec2 viewport);
LOOM_MANIPULATOR_API void applyDelta(scene::Transform& transform,
                                     const TransformDelta& delta);

class LOOM_MANIPULATOR_API Manipulator {
public:
    Manipulator();
    ~Manipulator();
    Manipulator(Manipulator&&) noexcept;
    Manipulator& operator=(Manipulator&&) noexcept;
    Manipulator(const Manipulator&) = delete;
    Manipulator& operator=(const Manipulator&) = delete;

    Kind kind() const noexcept;
    const ManipulatorMode* mode() const noexcept;
    Handle handle() const noexcept;
    bool dragging() const noexcept;

    void setKind(Kind kind);
    void setMode(std::unique_ptr<ManipulatorMode> mode);
    void setDofMask(DofMask mask) noexcept;
    DofMask dofMask() const noexcept;
    void setLinearAxis(const glm::dvec3& axis) noexcept;
    glm::dvec3 linearAxis() const noexcept;

    Hit hitTest(const Ray& ray, const scene::Transform& transform,
                double handle_size) const;

    bool begin(const Ray& ray, const scene::Transform& transform,
               double handle_size);

    TransformDelta update(const Ray& ray) const;

    void end() noexcept;

private:
    Kind                       kind_ = Kind::Translate;
    DofMask                    dof_mask_ = Dof::All;
    glm::dvec3                 linear_axis_{1.0, 0.0, 0.0};
    Handle                     active_handle_ = Handle::None;
    std::unique_ptr<ManipulatorMode> mode_;
};

}  // namespace loom::manipulator
