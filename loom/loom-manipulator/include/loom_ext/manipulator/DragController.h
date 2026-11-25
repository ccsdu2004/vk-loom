#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>
#include <loom_ext/scene/Scene.h>

#include <glm/gtc/quaternion.hpp>

namespace loom::manipulator {

// Tracks an active drag and converts ray updates into transform deltas.
class LOOM_MANIPULATOR_API DragController {
public:
    Handle handle() const noexcept { return active_; }
    bool dragging() const noexcept { return active_ != Handle::None; }

    bool begin(const Ray& ray, const scene::Transform& transform, Kind kind,
               double handle_size);

    TransformDelta update(const Ray& ray) const;

    void end() noexcept;

private:
    Kind              kind_ = Kind::Translate;
    Handle            active_ = Handle::None;
    scene::Transform  start_transform_{};
    glm::dvec3        start_point_{0.0};
    double            handle_size_ = 1.0;
};

}  // namespace loom::manipulator
