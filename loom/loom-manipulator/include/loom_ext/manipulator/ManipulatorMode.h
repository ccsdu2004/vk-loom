#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>
#include <loom_ext/scene/Scene.h>

namespace loom::manipulator {

// Extensible manipulator strategy. Built-in modes implement this interface;
// applications can provide their own mode and install it with
// Manipulator::setMode().
class LOOM_MANIPULATOR_API ManipulatorMode {
public:
    virtual ~ManipulatorMode() = default;

    virtual Kind kind() const noexcept = 0;

    virtual Hit hitTest(const Ray& ray,
                        const scene::Transform& transform,
                        double handle_size) const = 0;

    virtual bool begin(const Ray& ray,
                       const scene::Transform& transform,
                       double handle_size) = 0;

    virtual TransformDelta update(const Ray& ray) const = 0;

    virtual void end() noexcept = 0;
};

}  // namespace loom::manipulator
