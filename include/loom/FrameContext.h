#pragma once

#include <glm/glm.hpp>

namespace loom {

struct FrameParams {
    glm::mat4 view_matrix;
    glm::mat4 projection_matrix;
    glm::vec3 camera_position;
    float     time_seconds;
};

}  // namespace loom
