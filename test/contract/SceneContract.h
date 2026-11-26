#pragma once

#include <gtest/gtest.h>

#include <loom_ext/scene/Scene.h>

TEST(SceneContract, HierarchyParentingAndCycles) {
    loom::scene::Scene scene;
    const auto root = scene.create();
    const auto parent = scene.createChild(root);
    const auto child = scene.createChild(parent);
    ASSERT_NE(root, loom::scene::kInvalidEntity);
    ASSERT_NE(parent, loom::scene::kInvalidEntity);
    ASSERT_NE(child, loom::scene::kInvalidEntity);
    EXPECT_EQ(scene.parent(parent), root);
    EXPECT_EQ(scene.parent(child), parent);
    EXPECT_EQ(scene.childCount(root), 1u);
    EXPECT_EQ(scene.childCount(parent), 1u);

    auto cycle = scene.setParent(root, child);
    ASSERT_FALSE(cycle);
    EXPECT_EQ(cycle.error().code, loom::scene::SceneErrorCode::ParentCycle);

    auto missing = scene.setParent(loom::scene::kInvalidEntity, root);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code,
              loom::scene::SceneErrorCode::InvalidEntity);
}

TEST(SceneContract, DirtyTransformsPropagateToDescendants) {
    loom::scene::Scene scene;
    const auto root = scene.create();
    const auto child = scene.createChild(root);
    loom::scene::Transform root_transform;
    scene.setTransform(root, root_transform);
    loom::scene::Transform child_transform;
    child_transform.translation = glm::dvec3(1.0, 0.0, 0.0);
    scene.setTransform(child, child_transform);
    scene.updateWorldTransforms();
    ASSERT_NE(scene.world(child), nullptr);
    EXPECT_DOUBLE_EQ((*scene.world(child))[3][0], 1.0);

    root_transform.translation = glm::dvec3(5.0, 0.0, 0.0);
    scene.setTransform(root, root_transform);
    scene.updateWorldTransforms();
    EXPECT_DOUBLE_EQ((*scene.world(child))[3][0], 6.0);

    child_transform.translation = glm::dvec3(2.0, 0.0, 0.0);
    scene.setTransform(child, child_transform);
    scene.updateWorldTransforms();
    EXPECT_DOUBLE_EQ((*scene.world(child))[3][0], 7.0);
}

TEST(SceneContract, VisibilityAndRenderExtraction) {
    loom::scene::Scene scene;
    const auto root = scene.create();
    const auto child = scene.createChild(root);
    loom::scene::MeshRenderer renderer;
    renderer.layer_mask = 2;
    scene.setMeshRenderer(child, renderer);

    scene.updateWorldTransforms();
    std::vector<loom::RenderItem> items;
    scene.extractRenderItems(items, glm::dvec3(0.0));
    ASSERT_EQ(items.size(), 1u);

    scene.setVisible(root, false);
    EXPECT_FALSE(scene.effectiveVisible(child));
    items.clear();
    scene.extractRenderItems(items, glm::dvec3(0.0));
    EXPECT_TRUE(items.empty());

    scene.setVisible(root, true);
    EXPECT_TRUE(scene.effectiveVisible(child));
    items.clear();
    scene.extractRenderItems(items, glm::dvec3(0.0));
    EXPECT_EQ(items.size(), 1u);

    items.clear();
    scene.extractRenderItems(
        items, glm::dvec3(0.0),
        loom::scene::RenderItemFilter{
            .include_hidden = true, .use_layer_mask = true, .layer_mask = 2});
    ASSERT_EQ(items.size(), 1u);

    items.clear();
    scene.extractRenderItems(
        items, glm::dvec3(0.0),
        loom::scene::RenderItemFilter{
            .include_hidden = true, .use_layer_mask = true, .layer_mask = 4});
    EXPECT_TRUE(items.empty());
}

TEST(SceneContract, MeshRendererAccessAndDestroyDetachesChildren) {
    loom::scene::Scene scene;
    const auto parent = scene.create();
    const auto child = scene.createChild(parent);
    loom::scene::MeshRenderer renderer;
    scene.setMeshRenderer(child, renderer);
    EXPECT_NE(scene.meshRenderer(child), nullptr);
    scene.removeMeshRenderer(child);
    EXPECT_EQ(scene.meshRenderer(child), nullptr);

    scene.destroy(parent);
    EXPECT_FALSE(scene.alive(parent));
    EXPECT_TRUE(scene.alive(child));
    EXPECT_EQ(scene.parent(child), loom::scene::kInvalidEntity);
}

