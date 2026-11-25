#pragma once

#include <gtest/gtest.h>

#include <loom_ext/manipulator/FlyController.h>
#include <loom_ext/manipulator/Manipulator.h>
#include <loom_ext/manipulator/ManipulatorMode.h>

#include <memory>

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
