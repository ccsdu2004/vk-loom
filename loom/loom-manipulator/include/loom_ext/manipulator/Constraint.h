#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/ManipulatorTypes.h>
#include <loom_ext/manipulator/MotionCommand.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace loom::manipulator {

// Constraints inspect and modify a motion command before callbacks receive it.
// Derived constraints may implement only the command types they understand.
class LOOM_MANIPULATOR_API Constraint {
public:
    virtual ~Constraint() = default;

    virtual bool constrain(Translate1DCommand&) const { return false; }
    virtual bool constrain(Translate2DCommand&) const { return false; }
    virtual bool constrain(Translate3DCommand&) const { return false; }
    virtual bool constrain(Rotate3DCommand&) const { return false; }
    virtual bool constrain(Scale1DCommand&) const { return false; }
    virtual bool constrain(ScaleUniformCommand&) const { return false; }
};

// Locks selected translation/rotation/scale axes.
class LOOM_MANIPULATOR_API DofConstraint : public Constraint {
public:
    explicit DofConstraint(DofMask mask = Dof::All) : mask_(mask) {}

    DofMask mask() const noexcept { return mask_; }
    void setMask(DofMask mask) noexcept { mask_ = mask; }

    bool constrain(Translate1DCommand& command) const override;
    bool constrain(Translate2DCommand& command) const override;
    bool constrain(Translate3DCommand& command) const override;
    bool constrain(Rotate3DCommand& command) const override;
    bool constrain(Scale1DCommand& command) const override;
    bool constrain(ScaleUniformCommand& command) const override;

private:
    DofMask mask_;
};

inline bool DofConstraint::constrain(Translate1DCommand& command) const {
    const bool changed =
        (command.translation.x != 0.0 && (mask_ & Dof::TranslationX) == 0) ||
        (command.translation.y != 0.0 && (mask_ & Dof::TranslationY) == 0) ||
        (command.translation.z != 0.0 && (mask_ & Dof::TranslationZ) == 0);
    if ((mask_ & Dof::TranslationX) == 0) {
        command.translation.x = 0.0;
    }
    if ((mask_ & Dof::TranslationY) == 0) {
        command.translation.y = 0.0;
    }
    if ((mask_ & Dof::TranslationZ) == 0) {
        command.translation.z = 0.0;
    }
    return changed;
}

inline bool DofConstraint::constrain(Translate2DCommand& command) const {
    const bool changed =
        (command.translation.x != 0.0 && (mask_ & Dof::TranslationX) == 0) ||
        (command.translation.y != 0.0 && (mask_ & Dof::TranslationY) == 0) ||
        (command.translation.z != 0.0 && (mask_ & Dof::TranslationZ) == 0);
    if ((mask_ & Dof::TranslationX) == 0) {
        command.translation.x = 0.0;
    }
    if ((mask_ & Dof::TranslationY) == 0) {
        command.translation.y = 0.0;
    }
    if ((mask_ & Dof::TranslationZ) == 0) {
        command.translation.z = 0.0;
    }
    return changed;
}

inline bool DofConstraint::constrain(Translate3DCommand& command) const {
    const bool changed =
        (command.translation.x != 0.0 && (mask_ & Dof::TranslationX) == 0) ||
        (command.translation.y != 0.0 && (mask_ & Dof::TranslationY) == 0) ||
        (command.translation.z != 0.0 && (mask_ & Dof::TranslationZ) == 0);
    if ((mask_ & Dof::TranslationX) == 0) {
        command.translation.x = 0.0;
    }
    if ((mask_ & Dof::TranslationY) == 0) {
        command.translation.y = 0.0;
    }
    if ((mask_ & Dof::TranslationZ) == 0) {
        command.translation.z = 0.0;
    }
    return changed;
}

inline bool DofConstraint::constrain(Rotate3DCommand& command) const {
    const double w = std::clamp(command.rotation.w, -1.0, 1.0);
    const double sine = std::sqrt(std::max(0.0, 1.0 - w * w));
    if (sine < 0.000001) {
        return false;
    }
    const glm::dvec3 axis(command.rotation.x, command.rotation.y,
                          command.rotation.z);
    const glm::dvec3 normalized = axis / sine;
    const bool locked =
        (std::abs(normalized.x) > 0.9 && (mask_ & Dof::RotationX) == 0) ||
        (std::abs(normalized.y) > 0.9 && (mask_ & Dof::RotationY) == 0) ||
        (std::abs(normalized.z) > 0.9 && (mask_ & Dof::RotationZ) == 0);
    if (locked) {
        command.rotation = glm::dquat(1.0, 0.0, 0.0, 0.0);
    }
    return locked;
}

inline bool DofConstraint::constrain(Scale1DCommand& command) const {
    const glm::dvec3 axis = glm::normalize(command.axis);
    const bool locked =
        (std::abs(axis.x) > 0.9 && (mask_ & Dof::ScaleX) == 0) ||
        (std::abs(axis.y) > 0.9 && (mask_ & Dof::ScaleY) == 0) ||
        (std::abs(axis.z) > 0.9 && (mask_ & Dof::ScaleZ) == 0);
    if (locked) {
        command.scale = 1.0;
    }
    return locked;
}

inline bool DofConstraint::constrain(ScaleUniformCommand& command) const {
    if ((mask_ & Dof::Scale) != Dof::Scale) {
        command.scale = 1.0;
        return true;
    }
    return false;
}

class LOOM_MANIPULATOR_API GridConstraint : public Constraint {
public:
    GridConstraint(glm::dvec3 origin, glm::dvec3 spacing)
        : origin_(origin), spacing_(spacing) {}

    bool constrain(Translate1DCommand& command) const override {
        command.translation = snap(command.translation);
        return true;
    }
    bool constrain(Translate2DCommand& command) const override {
        command.translation = snap(command.translation);
        return true;
    }
    bool constrain(Translate3DCommand& command) const override {
        command.translation = snap(command.translation);
        return true;
    }

private:
    glm::dvec3 snap(glm::dvec3 value) const {
        for (int axis = 0; axis < 3; ++axis) {
            if (spacing_[axis] > 0.0) {
                value[axis] =
                    origin_[axis] +
                    std::round((value[axis] - origin_[axis]) / spacing_[axis]) *
                        spacing_[axis];
            }
        }
        return value;
    }

    glm::dvec3 origin_;
    glm::dvec3 spacing_;
};

class LOOM_MANIPULATOR_API PlaneConstraint : public Constraint {
public:
    explicit PlaneConstraint(glm::dvec3 normal)
        : normal_(glm::normalize(normal)) {}

    bool constrain(Translate1DCommand& command) const override {
        return project(command.translation);
    }
    bool constrain(Translate2DCommand& command) const override {
        return project(command.translation);
    }
    bool constrain(Translate3DCommand& command) const override {
        return project(command.translation);
    }

private:
    bool project(glm::dvec3& translation) const {
        const glm::dvec3 projected =
            translation - normal_ * glm::dot(translation, normal_);
        if (projected == translation) {
            return false;
        }
        translation = projected;
        return true;
    }

    glm::dvec3 normal_;
};

class LOOM_MANIPULATOR_API SurfaceConstraint : public Constraint {
public:
    using Projector = std::function<glm::dvec3(const glm::dvec3&)>;

    explicit SurfaceConstraint(Projector projector)
        : projector_(std::move(projector)) {}

    bool constrain(Translate1DCommand& command) const override {
        return project(command.translation);
    }
    bool constrain(Translate2DCommand& command) const override {
        return project(command.translation);
    }
    bool constrain(Translate3DCommand& command) const override {
        return project(command.translation);
    }

private:
    bool project(glm::dvec3& translation) const {
        if (!projector_) {
            return false;
        }
        translation = projector_(translation);
        return true;
    }

    Projector projector_;
};

}  // namespace loom::manipulator
