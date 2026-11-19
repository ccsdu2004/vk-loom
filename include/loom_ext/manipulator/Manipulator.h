#pragma once

#include <loom/Camera.h>
#include <loom_ext/Export.h>
#include <loom_ext/manipulator/DragController.h>
#include <loom_ext/manipulator/HitTester.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>
#include <loom_ext/scene/Scene.h>

namespace loom::manipulator {

LOOM_MANIPULATOR_API Ray rayFromScreen(const Camera& camera,
                                       glm::dvec2 screen,
                                       glm::dvec2 viewport);
LOOM_MANIPULATOR_API void applyDelta(scene::Transform& transform,
                                     const TransformDelta& delta);

class LOOM_MANIPULATOR_API Manipulator {
public:
    Kind kind() const noexcept;
    Handle handle() const noexcept;
    bool dragging() const noexcept;

    void setKind(Kind kind) noexcept;

    Hit hitTest(const Ray& ray, const scene::Transform& transform,
                double handle_size) const;

    bool begin(const Ray& ray, const scene::Transform& transform,
               double handle_size);

    TransformDelta update(const Ray& ray) const;

    void end() noexcept;

private:
    Kind         kind_ = Kind::Translate;
    DragController drag_{};
};

}  // namespace loom::manipulator
