#pragma once

#include <loom/Export.h>

#include <glm/glm.hpp>

namespace loom {

class LOOM_API Camera {
public:
    void setPerspective(float fov_deg, float aspect, float near_plane, float far_plane);
    void lookAt(const glm::vec3& eye, const glm::vec3& target, const glm::vec3& up);

    const glm::mat4& view() const noexcept;
    const glm::mat4& projection() const noexcept;
    glm::mat4 viewProjection() const noexcept;
    glm::vec3 position() const noexcept;

private:
    glm::mat4 view_{1.0f};
    glm::mat4 projection_{1.0f};
    glm::vec3 position_{0.0f};
};

}  // namespace loom
