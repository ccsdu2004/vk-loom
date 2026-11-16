#pragma once

#include <gtest/gtest.h>

#include <loom_ext/manipulator/Manipulator.h>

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
