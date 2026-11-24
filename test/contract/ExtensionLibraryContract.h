#pragma once

#include <gtest/gtest.h>

#include <loom_ext/anim/Anim.h>
#include <loom_ext/input/Input.h>
#include <loom_ext/scene/Scene.h>

#include <glm/gtc/quaternion.hpp>

#include <array>

TEST(ExtensionLibraries, AnimationSamplingAndBlending) {
    loom::anim::Clip clip;
    clip.name = "move";
    clip.duration = 1.0f;
    loom::anim::Sampler sampler;
    sampler.target = 0;
    sampler.path = loom::anim::Path::Translation;
    sampler.times = {0.0f, 1.0f};
    sampler.values = {glm::vec4(0.0f), glm::vec4(10.0f, 0.0f, 0.0f, 0.0f)};
    clip.samplers.push_back(sampler);

    loom::anim::Pose pose;
    pose.translations.resize(1);
    pose.rotations.resize(1, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    pose.scales.resize(1, glm::vec3(1.0f));
    loom::anim::apply(clip, 0.5f, pose);
    EXPECT_FLOAT_EQ(pose.translations[0].x, 5.0f);

    loom::anim::Pose other = pose;
    other.translations[0] = glm::vec3(0.0f);
    const loom::anim::Pose blended = loom::anim::blend(pose, other, 0.5f);
    EXPECT_FLOAT_EQ(blended.translations[0].x, 2.5f);
}

TEST(ExtensionLibraries, SceneHierarchyAndRelativeExtraction) {
    loom::scene::Scene scene;
    const loom::scene::Entity root = scene.create();
    const loom::scene::Entity child = scene.create();
    loom::scene::Transform root_transform;
    root_transform.translation = glm::dvec3(10.0, 0.0, 0.0);
    loom::scene::Transform child_transform;
    child_transform.translation = glm::dvec3(1.0, 2.0, 0.0);
    scene.setTransform(root, root_transform);
    scene.setTransform(child, child_transform);
    scene.setParent(child, root);

    loom::scene::MeshRenderer renderer;
    renderer.local_bounds.min = glm::vec3(-1.0f);
    renderer.local_bounds.max = glm::vec3(1.0f);
    scene.setMeshRenderer(child, renderer);
    scene.updateWorldTransforms();

    const glm::dmat4* world = scene.world(child);
    ASSERT_NE(world, nullptr);
    EXPECT_DOUBLE_EQ((*world)[3][0], 11.0);
    EXPECT_DOUBLE_EQ((*world)[3][1], 2.0);

    std::vector<loom::RenderItem> items;
    scene.extractRenderItems(items, glm::dvec3(10.0, 0.0, 0.0));
    ASSERT_EQ(items.size(), 1u);
    EXPECT_FLOAT_EQ(items[0].world_transform[3][0], 1.0f);
    EXPECT_FLOAT_EQ(items[0].world_transform[3][1], 2.0f);
    EXPECT_TRUE(items[0].bounds.isValid());
}

TEST(ExtensionLibraries, InputActionMapBindsKeysAndMouse) {
    loom::input::ActionMap actions;
    actions.bindKey("move.forward", loom::Key::W);
    actions.bindMouse("fire", loom::input::MouseButton::Left);
    EXPECT_TRUE(actions.hasAction("move.forward"));
    EXPECT_TRUE(actions.hasAction("fire"));
    EXPECT_EQ(actions.actionCount(), 2u);
}

TEST(ExtensionLibraries, InputActionMapSupportsCombinations) {
    loom::input::ActionMap actions;
    const std::array<loom::Key, 1> control = {loom::Key::LeftControl};
    actions.bindKey("save", loom::Key::S, control);

    std::array<loom::KeyState, loom::input::InputSnapshot::kKeyCount> states{};
    states[static_cast<size_t>(loom::Key::LeftControl)].down = true;
    states[static_cast<size_t>(loom::Key::S)].down = true;
    states[static_cast<size_t>(loom::Key::S)].pressed = true;

    auto snapshot = loom::input::InputSnapshot::fromStates(states);
    EXPECT_EQ(actions.state("save", snapshot),
              loom::input::ActionState::Pressed);

    states[static_cast<size_t>(loom::Key::S)].pressed = false;
    snapshot = loom::input::InputSnapshot::fromStates(states);
    EXPECT_EQ(actions.state("save", snapshot),
              loom::input::ActionState::Held);

    states[static_cast<size_t>(loom::Key::S)].down = false;
    states[static_cast<size_t>(loom::Key::S)].released = true;
    snapshot = loom::input::InputSnapshot::fromStates(states);
    EXPECT_EQ(actions.state("save", snapshot),
              loom::input::ActionState::Released);

    loom::MouseState mouse;
    mouse.left.down = true;
    mouse.left.pressed = true;
    const std::array<loom::Key, 1> shift = {loom::Key::LeftShift};
    actions.bindMouse("quick_fire", loom::input::MouseButton::Left, shift);
    states[static_cast<size_t>(loom::Key::LeftShift)].down = true;
    snapshot = loom::input::InputSnapshot::fromStates(states, mouse);
    EXPECT_EQ(actions.state("quick_fire", snapshot),
              loom::input::ActionState::Pressed);
}
