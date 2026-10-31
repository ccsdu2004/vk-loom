#pragma once

#include <gtest/gtest.h>

#include <loom/FrameContext.h>
#include <loom/RenderItem.h>
#include <loom/policy/CullPolicy.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <span>
#include <vector>

namespace {

loom::FrameParams makeCamera() {
    loom::FrameParams params{};
    params.view_matrix = glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f),
                                     glm::vec3(0.0f, 1.0f, 0.0f));
    params.projection_matrix =
        glm::perspectiveRH_ZO(glm::radians(45.0f), 1.0f, 0.1f, 100.0f);
    params.camera_position = glm::vec3(0.0f);
    params.time_seconds = 0.0f;
    return params;
}

loom::RenderItem makeItem(float x, float z) {
    loom::RenderItem item;
    item.bounds.min = glm::vec3(x - 0.5f, -0.5f, z - 0.5f);
    item.bounds.max = glm::vec3(x + 0.5f, 0.5f, z + 0.5f);
    return item;
}

}  // namespace

TEST(CullPolicy, NoneCullReturnsAll) {
    loom::NoneCullPolicy policy;
    std::vector<loom::RenderItem> items = {
        makeItem(0.0f, -2.0f),
        makeItem(100.0f, -2.0f),
        makeItem(0.0f, 2.0f),
    };

    auto visible = policy.cull(items, loom::FrameContext{}, makeCamera());
    EXPECT_EQ(visible.size(), 3u);
    EXPECT_STREQ(policy.name(), "NoneCullPolicy");
}

TEST(CullPolicy, FrustumKeepsItemInside) {
    loom::FrustumCullPolicy policy;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f)};

    auto visible = policy.cull(items, loom::FrameContext{}, makeCamera());
    ASSERT_EQ(visible.size(), 1u);
    EXPECT_STREQ(policy.name(), "FrustumCullPolicy");
}

TEST(CullPolicy, FrustumCullsItemBehindCamera) {
    loom::FrustumCullPolicy policy;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f),
                                           makeItem(0.0f, 2.0f)};

    auto visible = policy.cull(items, loom::FrameContext{}, makeCamera());
    ASSERT_EQ(visible.size(), 1u);
    EXPECT_EQ(visible[0].bounds.min.z, items[0].bounds.min.z);
}

TEST(CullPolicy, FrustumCullsItemOutsideSide) {
    loom::FrustumCullPolicy policy;
    std::vector<loom::RenderItem> items = {makeItem(100.0f, -2.0f)};

    auto visible = policy.cull(items, loom::FrameContext{}, makeCamera());
    EXPECT_TRUE(visible.empty());
}

TEST(CullPolicy, FrustumUsesFrameParamsCamera) {
    loom::FrustumCullPolicy policy;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f)};

    loom::FrameParams reversed = makeCamera();
    reversed.view_matrix =
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));

    auto visible = policy.cull(items, loom::FrameContext{}, reversed);
    EXPECT_TRUE(visible.empty());
}

TEST(CullPolicy, FrustumKeepsInvalidBounds) {
    loom::FrustumCullPolicy policy;
    std::vector<loom::RenderItem> items = {loom::RenderItem{}};

    auto visible = policy.cull(items, loom::FrameContext{}, makeCamera());
    ASSERT_EQ(visible.size(), 1u);
}

TEST(CullPolicy, DoesNotModifyInput) {
    loom::FrustumCullPolicy policy;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f)};
    const loom::BoundingBox before = items[0].bounds;

    auto visible = policy.cull(items, loom::FrameContext{}, makeCamera());
    EXPECT_EQ(items[0].bounds.min, before.min);
    EXPECT_EQ(items[0].bounds.max, before.max);
    EXPECT_EQ(visible.size(), 1u);
}
