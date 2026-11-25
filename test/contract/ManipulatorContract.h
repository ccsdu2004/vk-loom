#pragma once

#include <gtest/gtest.h>

#include <loom_ext/manipulator/Constraint.h>
#include <loom_ext/manipulator/Dragger.h>
#include <loom_ext/manipulator/DraggerCallback.h>
#include <loom_ext/manipulator/FlyController.h>
#include <loom_ext/manipulator/Manipulator.h>
#include <loom_ext/manipulator/ManipulatorMode.h>
#include <loom_ext/manipulator/MotionCommand.h>
#include <loom_ext/manipulator/PointerInfo.h>

#include <memory>

TEST(ExtensionLibraries, ManipulatorCommandsConstraintsAndCallbacks) {
    using namespace loom::manipulator;
    loom::scene::Transform target;
    TransformTargetCallback callback(&target);

    Translate3DCommand start;
    start.stage = MotionStage::Start;
    ASSERT_TRUE(callback.receive(start));

    Translate3DCommand move;
    move.translation = glm::dvec3(1.0, 2.0, 3.0);
    ASSERT_TRUE(callback.receive(move));
    EXPECT_NEAR(target.translation.x, 1.0, 1e-6);
    EXPECT_NEAR(target.translation.y, 2.0, 1e-6);
    EXPECT_NEAR(target.translation.z, 3.0, 1e-6);

    DofConstraint constraint(Dof::TranslationX | Dof::TranslationZ);
    ASSERT_TRUE(constraint.constrain(move));
    EXPECT_NEAR(move.translation.x, 1.0, 1e-6);
    EXPECT_NEAR(move.translation.y, 0.0, 1e-6);
    EXPECT_NEAR(move.translation.z, 3.0, 1e-6);

    Rotate3DCommand rotate;
    rotate.rotation = glm::angleAxis(1.0, glm::dvec3(0.0, 1.0, 0.0));
    DofConstraint rotation_lock(Dof::All & ~Dof::RotationY);
    ASSERT_TRUE(rotation_lock.constrain(rotate));
    EXPECT_NEAR(rotate.rotation.w, 1.0, 1e-6);
}

TEST(ExtensionLibraries, ManipulatorCompositeDraggerRoutesToChild) {
    using namespace loom::manipulator;
    class ChildDragger final : public Dragger {
    public:
        std::string_view name() const noexcept override { return "child"; }
        Hit hitTest(const PointerInfo&, const loom::scene::Transform&) const override {
            Hit hit;
            hit.handle = Handle::X;
            return hit;
        }
        bool begin(const PointerInfo&, const loom::scene::Transform&) override {
            return true;
        }
        bool update(const PointerInfo&) override {
            Translate3DCommand command;
            command.stage = MotionStage::Move;
            command.translation = glm::dvec3(1.0, 0.0, 0.0);
            return dispatch(command);
        }
        void end() noexcept override {}
    };

    CompositeDragger composite;
    auto child = std::make_unique<ChildDragger>();
    auto* child_ptr = child.get();
    loom::scene::Transform target;
    child->addCallback(
        std::make_shared<TransformTargetCallback>(&target));
    composite.addDragger(std::move(child));

    PointerInfo pointer;
    pointer.stage = PointerStage::Start;
    ASSERT_TRUE(composite.begin(pointer, target));
    pointer.stage = PointerStage::Move;
    ASSERT_TRUE(composite.update(pointer));
    EXPECT_NEAR(target.translation.x, 1.0, 1e-6);
    pointer.stage = PointerStage::Finish;
    composite.handle(pointer, target);
    EXPECT_NEAR(target.translation.x, 1.0, 1e-6);
    (void)child_ptr;
}

TEST(ExtensionLibraries, ManipulatorTranslateAndScale) {
    loom::manipulator::Manipulator manipulator;
    loom::scene::Transform transform;
    const loom::manipulator::Ray start{
        glm::dvec3(0.0, 0.0, 5.0), glm::dvec3(0.0, 0.0, -1.0)};
    ASSERT_TRUE(manipulator.begin(start, transform, 2.0));
    EXPECT_EQ(manipulator.handle(), loom::manipulator::Handle::X);
    const loom::manipulator::Ray moved{
        glm::dvec3(1.0, 0.0, 5.0), glm::dvec3(0.0, 0.0, -1.0)};
    auto delta = manipulator.update(moved);
    EXPECT_NEAR(delta.translation.x, 1.0, 1e-6);
    manipulator.end();

    manipulator.setKind(loom::manipulator::Kind::Scale);
    ASSERT_TRUE(manipulator.begin(start, transform, 2.0));
    delta = manipulator.update(moved);
    EXPECT_NEAR(delta.scale.x, 1.5, 1e-6);
}

TEST(ExtensionLibraries, ManipulatorFreeLinearAndDofLocks) {
    using namespace loom::manipulator;
    Manipulator manipulator;
    loom::scene::Transform transform;
    const Ray start{glm::dvec3(0.0, 0.0, 5.0),
                    glm::dvec3(0.0, 0.0, -1.0)};
    const Ray moved{glm::dvec3(1.0, 0.0, 5.0),
                    glm::dvec3(0.0, 0.0, -1.0)};

    manipulator.setKind(Kind::Free);
    ASSERT_TRUE(manipulator.begin(start, transform, 1.0));
    auto delta = manipulator.update(moved);
    EXPECT_NEAR(delta.translation.x, 1.0, 1e-6);
    manipulator.end();

    manipulator.setKind(Kind::Linear);
    manipulator.setLinearAxis(glm::dvec3(1.0, 0.0, 0.0));
    ASSERT_TRUE(manipulator.begin(start, transform, 1.0));
    delta = manipulator.update(moved);
    EXPECT_NEAR(delta.translation.x, 1.0, 1e-6);
    EXPECT_NEAR(delta.translation.y, 0.0, 1e-6);
    manipulator.end();

    manipulator.setKind(Kind::Free);
    manipulator.setDofMask(Dof::TranslationY | Dof::TranslationZ);
    ASSERT_TRUE(manipulator.begin(start, transform, 1.0));
    delta = manipulator.update(moved);
    EXPECT_NEAR(delta.translation.x, 0.0, 1e-6);
    manipulator.end();
}

TEST(ExtensionLibraries, ManipulatorFlyController) {
    loom::manipulator::FlyController controller;
    loom::manipulator::FlyInput input;
    input.movement = glm::dvec3(0.0, 0.0, 1.0);
    controller.update(input, 1.0);
    EXPECT_NEAR(controller.transform().translation.z, 4.0, 1e-6);

    input.movement = glm::dvec3(0.0);
    input.yaw = 1.0;
    controller.update(input, 1.0);
    const glm::dvec3 forward =
        controller.transform().rotation * glm::dvec3(0.0, 0.0, 1.0);
    EXPECT_GT(forward.x, 0.0);
}

TEST(ExtensionLibraries, ManipulatorSupportsCustomModes) {
    using namespace loom::manipulator;
    class CustomMode final : public ManipulatorMode {
    public:
        Kind kind() const noexcept override { return Kind::Custom; }
        Hit hitTest(const Ray&, const loom::scene::Transform&,
                    double) const override {
            Hit hit;
            hit.handle = Handle::X;
            hit.distance = 0.0;
            return hit;
        }
        bool begin(const Ray&, const loom::scene::Transform&,
                   double) override {
            return true;
        }
        TransformDelta update(const Ray&) const override {
            TransformDelta delta;
            delta.translation = glm::dvec3(2.0, 0.0, 0.0);
            return delta;
        }
        void end() noexcept override {}
    };

    Manipulator manipulator;
    manipulator.setMode(std::make_unique<CustomMode>());
    EXPECT_EQ(manipulator.kind(), Kind::Custom);
    const loom::scene::Transform transform{};
    const Ray ray{glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -1.0)};
    ASSERT_TRUE(manipulator.begin(ray, transform, 1.0));
    EXPECT_NEAR(manipulator.update(ray).translation.x, 2.0, 1e-6);
}

TEST(ExtensionLibraries, ManipulatorRotateRing) {
    loom::manipulator::Manipulator manipulator;
    manipulator.setKind(loom::manipulator::Kind::Rotate);
    loom::scene::Transform transform;
    const loom::manipulator::Ray start{
        glm::dvec3(0.8, 0.0, 5.0), glm::dvec3(0.0, 0.0, -1.0)};
    ASSERT_TRUE(manipulator.begin(start, transform, 1.0));
    EXPECT_EQ(manipulator.handle(), loom::manipulator::Handle::Z);
    const loom::manipulator::Ray moved{
        glm::dvec3(0.0, 0.8, 5.0), glm::dvec3(0.0, 0.0, -1.0)};
    const auto delta = manipulator.update(moved);
    const glm::dvec3 rotated = delta.rotation * glm::dvec3(1.0, 0.0, 0.0);
    EXPECT_NEAR(rotated.y, 1.0, 1e-6);
}
