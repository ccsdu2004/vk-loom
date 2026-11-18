#pragma once

#include <loom/Camera.h>
#include <loom_ext/scene/Scene.h>

#include <loom_ext/Export.h>

#include <glm/gtc/quaternion.hpp>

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

LOOM_MANIPULATOR_API Ray rayFromScreen(const Camera& camera,
                                       glm::dvec2 screen,
                                       glm::dvec2 viewport);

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
    Kind kind_ = Kind::Translate;
    Handle active_ = Handle::None;
    scene::Transform start_transform_{};
    glm::dvec3 start_point_{0.0};
    double handle_size_ = 1.0;
};

LOOM_MANIPULATOR_API void applyDelta(scene::Transform& transform,
                                     const TransformDelta& delta);

}  // namespace loom::manipulator
