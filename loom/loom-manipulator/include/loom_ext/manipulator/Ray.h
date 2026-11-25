#pragma once

#include <glm/glm.hpp>

#include <loom/Camera.h>
#include <loom_ext/Export.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>

namespace loom::manipulator {

LOOM_MANIPULATOR_API Ray rayFromScreen(const Camera& camera,
                                       glm::dvec2 screen,
                                       glm::dvec2 viewport);

}  // namespace loom::manipulator

