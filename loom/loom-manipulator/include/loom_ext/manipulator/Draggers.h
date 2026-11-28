#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/Dragger.h>

#include <glm/glm.hpp>

#include <memory>

namespace loom::manipulator {

class LOOM_MANIPULATOR_API TranslateAxisDragger final : public Dragger {
public:
    explicit TranslateAxisDragger(glm::dvec3 local_axis = {1.0, 0.0, 0.0});

    std::string_view name() const noexcept override;
    glm::dvec3 axis() const noexcept;
    void setAxis(const glm::dvec3& axis) noexcept;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    glm::dvec3       axis_{1.0, 0.0, 0.0};
    scene::Transform start_{};
    glm::dvec3       world_axis_{1.0, 0.0, 0.0};
    double           start_parameter_ = 0.0;
    double           handle_size_ = 1.0;
    glm::dvec3       last_translation_{0.0};
    bool             active_ = false;
};

class LOOM_MANIPULATOR_API TranslatePlaneDragger final : public Dragger {
public:
    explicit TranslatePlaneDragger(glm::dvec3 local_normal = {0.0, 0.0, 1.0});

    std::string_view name() const noexcept override;
    glm::dvec3 normal() const noexcept;
    void setNormal(const glm::dvec3& normal) noexcept;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    glm::dvec3       normal_{0.0, 0.0, 1.0};
    scene::Transform start_{};
    glm::dvec3       world_normal_{0.0, 0.0, 1.0};
    glm::dvec3       start_point_{0.0};
    glm::dvec3       last_translation_{0.0};
    bool             active_ = false;
};

class LOOM_MANIPULATOR_API RotateRingDragger final : public Dragger {
public:
    explicit RotateRingDragger(glm::dvec3 local_axis = {0.0, 0.0, 1.0});

    std::string_view name() const noexcept override;
    glm::dvec3 axis() const noexcept;
    void setAxis(const glm::dvec3& axis) noexcept;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    glm::dvec3       axis_{0.0, 0.0, 1.0};
    scene::Transform start_{};
    glm::dvec3       world_axis_{0.0, 0.0, 1.0};
    glm::dvec3       start_point_{0.0};
    glm::dquat       last_rotation_{1.0, 0.0, 0.0, 0.0};
    double           handle_size_ = 1.0;
    bool             active_ = false;
};

class LOOM_MANIPULATOR_API ScaleAxisDragger final : public Dragger {
public:
    explicit ScaleAxisDragger(glm::dvec3 local_axis = {1.0, 0.0, 0.0});

    std::string_view name() const noexcept override;
    glm::dvec3 axis() const noexcept;
    void setAxis(const glm::dvec3& axis) noexcept;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    glm::dvec3       axis_{1.0, 0.0, 0.0};
    scene::Transform start_{};
    glm::dvec3       world_axis_{1.0, 0.0, 0.0};
    double           start_parameter_ = 0.0;
    double           handle_size_ = 1.0;
    double           last_scale_ = 1.0;
    bool             active_ = false;
};

class LOOM_MANIPULATOR_API UniformScaleDragger final : public Dragger {
public:
    UniformScaleDragger() = default;

    std::string_view name() const noexcept override;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    scene::Transform start_{};
    glm::dvec3       start_point_{0.0};
    double           start_distance_ = 1.0;
    double           last_scale_ = 1.0;
    bool             active_ = false;
};

class LOOM_MANIPULATOR_API FreeTranslateDragger final : public Dragger {
public:
    FreeTranslateDragger() = default;

    std::string_view name() const noexcept override;

    Hit hitTest(const PointerInfo& pointer,
                const scene::Transform& transform) const override;
    bool begin(const PointerInfo& pointer,
               const scene::Transform& transform) override;
    bool update(const PointerInfo& pointer) override;
    void end() noexcept override;

private:
    scene::Transform start_{};
    glm::dvec3       plane_normal_{0.0, 0.0, 1.0};
    glm::dvec3       start_point_{0.0};
    glm::dvec3       last_translation_{0.0};
    bool             active_ = false;
};

}  // namespace loom::manipulator

