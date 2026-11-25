#pragma once

#include <gtest/gtest.h>

#include <loom_ext/manipulator/CameraManipulator.h>
#include <loom_ext/manipulator/Constraint.h>
#include <loom_ext/manipulator/Dragger.h>
#include <loom_ext/manipulator/DraggerCallback.h>
#include <loom_ext/manipulator/DraggerRegistry.h>
#include <loom_ext/manipulator/Draggers.h>
#include <loom_ext/manipulator/FlyController.h>
#include <loom_ext/manipulator/Manipulator.h>
#include <loom_ext/manipulator/ManipulatorMode.h>
#include <loom_ext/manipulator/MotionCommand.h>
#include <loom_ext/manipulator/PointerInfo.h>

#include <memory>

TEST(ExtensionLibraries, ManipulatorConstraintsAndRegistry) {
    using namespace loom::manipulator;
    Translate3DCommand command;
    command.translation = glm::dvec3(1.2, 2.6, -0.4);
    GridConstraint grid(glm::dvec3(0.0), glm::dvec3(1.0));
    ASSERT_TRUE(grid.constrain(command));
    EXPECT_NEAR(command.translation.x, 1.0, 1e-6);
    EXPECT_NEAR(command.translation.y, 3.0, 1e-6);
    EXPECT_NEAR(command.translation.z, 0.0, 1e-6);

    command.translation = glm::dvec3(1.0, 2.0, 3.0);
    PlaneConstraint plane(glm::dvec3(0.0, 0.0, 1.0));
    ASSERT_TRUE(plane.constrain(command));
    EXPECT_NEAR(command.translation.z, 0.0, 1e-6);

    command.translation = glm::dvec3(1.0, 2.0, 3.0);
    SurfaceConstraint surface([](const glm::dvec3& value) {
        return glm::dvec3(value.x, 0.0, value.z);
    });
    ASSERT_TRUE(surface.constrain(command));
    EXPECT_NEAR(command.translation.y, 0.0, 1e-6);

    DraggerRegistry& registry = DraggerRegistry::builtins();
    EXPECT_TRUE(registry.contains("translate_x"));
    EXPECT_TRUE(registry.contains("rotate_z"));
    EXPECT_TRUE(registry.contains("scale_uniform"));
    auto dragger = registry.create("translate_y");
    ASSERT_NE(dragger, nullptr);
    EXPECT_EQ(dragger->name(), "TranslateAxisDragger");
    EXPECT_EQ(registry.create("missing"), nullptr);
}

TEST(ExtensionLibraries, ManipulatorCameraManipulators) {
    using namespace loom::manipulator;
    loom::Camera camera;
    OrbitCameraManipulator orbit;
    orbit.setTarget(glm::dvec3(0.0));
    orbit.setDistance(5.0);
    orbit.setYawPitch(0.0, 0.0);
    CameraInput input;
    input.left_down = true;
    input.delta = glm::dvec2(10.0, 0.0);
    ASSERT_TRUE(orbit.handle(input, camera));
    EXPECT_GT(std::abs(orbit.yaw()), 0.0);
    input = CameraInput{};
    input.scroll = 1.0;
    ASSERT_TRUE(orbit.handle(input, camera));
    EXPECT_LT(orbit.distance(), 5.0);

    FlyCameraManipulator fly;
    fly.setMoveSpeed(2.0);
    input = CameraInput{};
    input.movement = glm::dvec3(0.0, 0.0, 1.0);
    input.delta_seconds = 1.0;
    ASSERT_TRUE(fly.handle(input, camera));
    EXPECT_NEAR(fly.position().z, 2.0, 1e-6);

    FirstPersonCameraManipulator first_person;
    first_person.setMoveSpeed(2.0);
    input = CameraInput{};
    input.movement = glm::dvec3(0.0, 1.0, 1.0);
    input.delta_seconds = 1.0;
    ASSERT_TRUE(first_person.handle(input, camera));
    EXPECT_NEAR(first_person.position().y, 0.0, 1e-6);
    EXPECT_NEAR(first_person.position().z, 2.0, 1e-6);
}

TEST(ExtensionLibraries, ManipulatorBuiltinDraggersEmitCommands) {
    using namespace loom::manipulator;
    PointerInfo pointer;
    pointer.handle_size = 2.0;
    pointer.stage = PointerStage::Start;
    pointer.ray = Ray{glm::dvec3(0.0, 0.0, 5.0),
                      glm::dvec3(0.0, 0.0, -1.0)};
    PointerInfo moved = pointer;
    moved.ray.origin = glm::dvec3(1.0, 0.0, 5.0);

    loom::scene::Transform target;
    TransformTargetCallback callback(&target);

    TranslateAxisDragger translate(glm::dvec3(1.0, 0.0, 0.0));
    translate.addCallback(std::make_shared<TransformTargetCallback>(&target));
    ASSERT_TRUE(translate.begin(pointer, target));
    moved.stage = PointerStage::Move;
    ASSERT_TRUE(translate.update(moved));
    EXPECT_NEAR(target.translation.x, 1.0, 1e-6);
    translate.end();

    loom::scene::Transform plane_target;
    TranslatePlaneDragger plane(glm::dvec3(0.0, 0.0, 1.0));
    plane.addCallback(
        std::make_shared<TransformTargetCallback>(&plane_target));
    ASSERT_TRUE(plane.begin(pointer, plane_target));
    ASSERT_TRUE(plane.update(moved));
    EXPECT_NEAR(plane_target.translation.x, 1.0, 1e-6);
    plane.end();

    loom::scene::Transform rotate_target;
    PointerInfo rotate_start = pointer;
    rotate_start.handle_size = 1.0;
    rotate_start.ray.origin = glm::dvec3(0.8, 0.0, 5.0);
    PointerInfo rotate_move = rotate_start;
    rotate_move.ray.origin = glm::dvec3(0.0, 0.8, 5.0);
    rotate_move.stage = PointerStage::Move;
    RotateRingDragger rotate(glm::dvec3(0.0, 0.0, 1.0));
    rotate.addCallback(
        std::make_shared<TransformTargetCallback>(&rotate_target));
    ASSERT_TRUE(rotate.begin(rotate_start, rotate_target));
    ASSERT_TRUE(rotate.update(rotate_move));
    const glm::dvec3 rotated =
        rotate_target.rotation * glm::dvec3(1.0, 0.0, 0.0);
    EXPECT_NEAR(rotated.y, 1.0, 1e-6);
    rotate.end();

    loom::scene::Transform scale_target;
    PointerInfo scale_move = pointer;
    scale_move.ray.origin = glm::dvec3(1.0, 0.0, 5.0);
    scale_move.stage = PointerStage::Move;
    ScaleAxisDragger scale(glm::dvec3(1.0, 0.0, 0.0));
    scale.addCallback(
        std::make_shared<TransformTargetCallback>(&scale_target));
    ASSERT_TRUE(scale.begin(pointer, scale_target));
    ASSERT_TRUE(scale.update(scale_move));
    EXPECT_NEAR(scale_target.scale.x, 1.5, 1e-6);
    scale.end();

    loom::scene::Transform free_target;
    FreeTranslateDragger free_move;
    free_move.addCallback(
        std::make_shared<TransformTargetCallback>(&free_target));
    ASSERT_TRUE(free_move.begin(pointer, free_target));
    ASSERT_TRUE(free_move.update(moved));
    EXPECT_NEAR(free_target.translation.x, 1.0, 1e-6);
    free_move.end();
}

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
