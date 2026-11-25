#include <loom/Camera.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace loom {

void Camera::setPerspective(float fov_deg, float aspect, float near_plane, float far_plane) {
    const float f = 1.0f / std::tan(glm::radians(fov_deg) * 0.5f);
    const float depth_range = near_plane - far_plane;

    projection_ = glm::mat4(0.0f);
    projection_[0][0] = f / aspect;
    // Vulkan NDC has +Y pointing down; flip the GL-style Y row so world +Y
    // renders toward the top of the framebuffer.
    projection_[1][1] = -f;
    projection_[2][2] = far_plane / depth_range;
    projection_[3][2] = (far_plane * near_plane) / depth_range;
    projection_[2][3] = -1.0f;
}

void Camera::lookAt(const glm::vec3& eye, const glm::vec3& target, const glm::vec3& up) {
    view_ = glm::lookAt(eye, target, up);
    position_ = eye;
}

const glm::mat4& Camera::view() const noexcept {
    return view_;
}

const glm::mat4& Camera::projection() const noexcept {
    return projection_;
}

glm::mat4 Camera::viewProjection() const noexcept {
    return projection_ * view_;
}

glm::vec3 Camera::position() const noexcept {
    return position_;
}

}  // namespace loom
