#pragma once

#include <glm/glm.hpp>

#include <loom_ext/manipulator/ManipulatorTypes.h>

#include <cstdint>

namespace loom::manipulator {

enum class PointerStage : uint8_t {
    Start,
    Move,
    Finish,
};

enum class PointerButton : uint8_t {
    None,
    Left,
    Right,
    Middle,
};

// Snapshot passed to draggers. Unlike a raw Ray this also carries the camera
// basis and interaction state needed by OSG-style draggers/constraints.
struct LOOM_MANIPULATOR_API PointerInfo {
    Ray            ray{};
    glm::dvec2     screen{0.0};
    glm::dvec2     viewport{0.0};
    glm::dvec3     camera_position{0.0};
    glm::dvec3     camera_right{1.0, 0.0, 0.0};
    glm::dvec3     camera_up{0.0, 1.0, 0.0};
    glm::dvec3     camera_forward{0.0, 0.0, -1.0};
    double         handle_size = 1.0;
    PointerStage   stage = PointerStage::Move;
    PointerButton  button = PointerButton::None;
    uint32_t       modifiers = 0;
};

}  // namespace loom::manipulator
