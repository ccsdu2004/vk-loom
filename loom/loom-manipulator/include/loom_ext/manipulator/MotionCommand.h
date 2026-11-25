#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <loom_ext/Export.h>

#include <cstdint>
#include <memory>

namespace loom::manipulator {

enum class MotionStage : uint8_t {
    Start,
    Move,
    Finish,
};

// Base class for commands emitted by a Dragger. Commands are cumulative from
// the start of a drag; the callback restores the start transform before
// applying the latest command.
class LOOM_MANIPULATOR_API MotionCommand {
public:
    virtual ~MotionCommand() = default;

    MotionStage stage = MotionStage::Move;
    glm::dmat4  local_to_world{1.0};
    glm::dmat4  world_to_local{1.0};

    virtual glm::dmat4 motionMatrix() const = 0;
    virtual std::unique_ptr<MotionCommand> inverse() const = 0;
};

class LOOM_MANIPULATOR_API Translate1DCommand : public MotionCommand {
public:
    glm::dvec3 origin{0.0};
    glm::dvec3 axis{1.0, 0.0, 0.0};
    glm::dvec3 translation{0.0};

    glm::dmat4 motionMatrix() const override {
        return glm::translate(glm::dmat4(1.0), translation);
    }
    std::unique_ptr<MotionCommand> inverse() const override {
        auto result = std::make_unique<Translate1DCommand>(*this);
        result->translation = -translation;
        return result;
    }
};

class LOOM_MANIPULATOR_API Translate2DCommand : public MotionCommand {
public:
    glm::dvec3 origin{0.0};
    glm::dvec3 normal{0.0, 0.0, 1.0};
    glm::dvec3 translation{0.0};

    glm::dmat4 motionMatrix() const override {
        return glm::translate(glm::dmat4(1.0), translation);
    }
    std::unique_ptr<MotionCommand> inverse() const override {
        auto result = std::make_unique<Translate2DCommand>(*this);
        result->translation = -translation;
        return result;
    }
};

class LOOM_MANIPULATOR_API Translate3DCommand : public MotionCommand {
public:
    glm::dvec3 translation{0.0};

    glm::dmat4 motionMatrix() const override {
        return glm::translate(glm::dmat4(1.0), translation);
    }
    std::unique_ptr<MotionCommand> inverse() const override {
        auto result = std::make_unique<Translate3DCommand>(*this);
        result->translation = -translation;
        return result;
    }
};

class LOOM_MANIPULATOR_API Rotate3DCommand : public MotionCommand {
public:
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};

    glm::dmat4 motionMatrix() const override {
        return glm::mat4_cast(rotation);
    }
    std::unique_ptr<MotionCommand> inverse() const override {
        auto result = std::make_unique<Rotate3DCommand>(*this);
        result->rotation = glm::conjugate(rotation);
        return result;
    }
};

class LOOM_MANIPULATOR_API Scale1DCommand : public MotionCommand {
public:
    glm::dvec3 axis{1.0, 0.0, 0.0};
    glm::dvec3 center{0.0};
    double     scale = 1.0;

    glm::dmat4 motionMatrix() const override {
        const glm::dvec3 a = glm::normalize(axis);
        glm::dmat4 rotation(1.0);
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                rotation[row][column] =
                    (row == column ? 1.0 : 0.0) +
                    (scale - 1.0) * a[row] * a[column];
            }
        }
        return glm::translate(glm::dmat4(1.0), -center) * rotation *
               glm::translate(glm::dmat4(1.0), center);
    }
    std::unique_ptr<MotionCommand> inverse() const override {
        auto result = std::make_unique<Scale1DCommand>(*this);
        result->scale = scale != 0.0 ? 1.0 / scale : 1.0;
        return result;
    }
};

class LOOM_MANIPULATOR_API ScaleUniformCommand : public MotionCommand {
public:
    double     scale = 1.0;
    glm::dvec3 center{0.0};

    glm::dmat4 motionMatrix() const override {
        return glm::translate(glm::dmat4(1.0), -center) *
               glm::scale(glm::dmat4(1.0), glm::dvec3(scale)) *
               glm::translate(glm::dmat4(1.0), center);
    }
    std::unique_ptr<MotionCommand> inverse() const override {
        auto result = std::make_unique<ScaleUniformCommand>(*this);
        result->scale = scale != 0.0 ? 1.0 / scale : 1.0;
        return result;
    }
};

}  // namespace loom::manipulator
