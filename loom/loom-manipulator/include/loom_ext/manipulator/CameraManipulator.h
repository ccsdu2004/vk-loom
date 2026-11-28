#pragma once

#include <glm/glm.hpp>

#include <loom/Camera.h>
#include <loom_ext/Export.h>

namespace loom::manipulator {

struct LOOM_MANIPULATOR_API CameraInput {
    glm::dvec2 mouse{0.0};
    glm::dvec2 delta{0.0};
    glm::dvec3 movement{0.0};
    double     scroll = 0.0;
    double     delta_seconds = 0.0;
    bool       left_down = false;
    bool       right_down = false;
    bool       middle_down = false;
};

class LOOM_MANIPULATOR_API CameraManipulator {
public:
    virtual ~CameraManipulator() = default;
    virtual bool handle(const CameraInput& input, Camera& camera) = 0;
    virtual void apply(Camera& camera) const = 0;
};

class LOOM_MANIPULATOR_API OrbitCameraManipulator
    : public CameraManipulator {
public:
    void setTarget(const glm::dvec3& target) noexcept;
    const glm::dvec3& target() const noexcept;

    void setDistance(double distance) noexcept;
    double distance() const noexcept;

    void setYawPitch(double yaw, double pitch) noexcept;
    double yaw() const noexcept;
    double pitch() const noexcept;

    void setRotateSpeed(double radians_per_pixel) noexcept;
    void setPanSpeed(double units_per_pixel) noexcept;
    void setZoomSpeed(double units_per_scroll) noexcept;
    void setDistanceLimits(double minimum, double maximum) noexcept;

    bool handle(const CameraInput& input, Camera& camera) override;
    void apply(Camera& camera) const override;

    glm::dvec3 position() const noexcept;

private:

    glm::dvec3 target_{0.0};
    double     distance_ = 5.0;
    double     yaw_ = 0.0;
    double     pitch_ = 0.0;
    double     rotate_speed_ = 0.01;
    double     pan_speed_ = 0.01;
    double     zoom_speed_ = 0.15;
    double     min_distance_ = 0.1;
    double     max_distance_ = 1000.0;
};

class LOOM_MANIPULATOR_API FlyCameraManipulator : public CameraManipulator {
public:
    void setPosition(const glm::dvec3& position) noexcept;
    const glm::dvec3& position() const noexcept;

    void setYawPitch(double yaw, double pitch) noexcept;
    double yaw() const noexcept;
    double pitch() const noexcept;

    void setMoveSpeed(double units_per_second) noexcept;
    void setRotateSpeed(double radians_per_pixel) noexcept;
    void setPitchLimits(double minimum, double maximum) noexcept;

    bool handle(const CameraInput& input, Camera& camera) override;
    void apply(Camera& camera) const override;

    glm::dvec3 forward() const noexcept;
    glm::dvec3 right() const noexcept;
    glm::dvec3 up() const noexcept;

private:

    glm::dvec3 position_{0.0};
    double     yaw_ = 0.0;
    double     pitch_ = 0.0;
    double     move_speed_ = 4.0;
    double     rotate_speed_ = 0.005;
    double     min_pitch_ = -1.5;
    double     max_pitch_ = 1.5;
};

class LOOM_MANIPULATOR_API FirstPersonCameraManipulator
    : public CameraManipulator {
public:
    void setPosition(const glm::dvec3& position) noexcept;
    const glm::dvec3& position() const noexcept;

    void setYawPitch(double yaw, double pitch) noexcept;
    double yaw() const noexcept;
    double pitch() const noexcept;

    void setMoveSpeed(double units_per_second) noexcept;
    void setRotateSpeed(double radians_per_pixel) noexcept;
    void setPitchLimits(double minimum, double maximum) noexcept;

    bool handle(const CameraInput& input, Camera& camera) override;
    void apply(Camera& camera) const override;

private:
    glm::dvec3 position_{0.0};
    double     yaw_ = 0.0;
    double     pitch_ = 0.0;
    double     move_speed_ = 4.0;
    double     rotate_speed_ = 0.005;
    double     min_pitch_ = -1.5;
    double     max_pitch_ = 1.5;
};

}  // namespace loom::manipulator

