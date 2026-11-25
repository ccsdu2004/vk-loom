#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/manipulator/MotionCommand.h>
#include <loom_ext/scene/Scene.h>

namespace loom::manipulator {

class LOOM_MANIPULATOR_API DraggerCallback {
public:
    virtual ~DraggerCallback() = default;
    virtual bool receive(const MotionCommand& command) = 0;
};

// Applies cumulative drag commands to a scene transform. The start transform is
// captured on MotionStage::Start, so each Move command is evaluated from the
// same base pose.
class LOOM_MANIPULATOR_API TransformTargetCallback final
    : public DraggerCallback {
public:
    explicit TransformTargetCallback(scene::Transform* target = nullptr);
    ~TransformTargetCallback() override = default;

    void setTarget(scene::Transform* target) noexcept;
    scene::Transform* target() const noexcept;

    bool receive(const MotionCommand& command) override;

private:
    scene::Transform* target_ = nullptr;
    scene::Transform  start_{};
    bool              started_ = false;
};

}  // namespace loom::manipulator
