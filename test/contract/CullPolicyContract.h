#pragma once

#include <gtest/gtest.h>

#include <loom/FrameContext.h>
#include <loom/RenderItem.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/policy/CullPolicy.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <span>
#include <vector>

namespace {

loom::FrameParams makeCamera() {
    loom::FrameParams params;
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
    auto policy_ptr = loom::createNoneCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {
        makeItem(0.0f, -2.0f),
        makeItem(100.0f, -2.0f),
        makeItem(0.0f, 2.0f),
    };

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    ASSERT_EQ(visible.size(), 3u);
    EXPECT_EQ(visible[0], 0u);
    EXPECT_EQ(visible[1], 1u);
    EXPECT_EQ(visible[2], 2u);
    EXPECT_STREQ(policy.name(), "NoneCullPolicy");
}

TEST(CullPolicy, FrustumKeepsItemInside) {
    auto policy_ptr = loom::createFrustumCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f)};

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    ASSERT_EQ(visible.size(), 1u);
    EXPECT_EQ(visible[0], 0u);
    EXPECT_STREQ(policy.name(), "FrustumCullPolicy");
}

TEST(CullPolicy, FrustumCullsItemBehindCamera) {
    auto policy_ptr = loom::createFrustumCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f),
                                           makeItem(0.0f, 2.0f)};

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    ASSERT_EQ(visible.size(), 1u);
    EXPECT_EQ(visible[0], 0u);
}

TEST(CullPolicy, FrustumCullsItemOutsideSide) {
    auto policy_ptr = loom::createFrustumCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {makeItem(100.0f, -2.0f)};

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    EXPECT_TRUE(visible.empty());
}

TEST(CullPolicy, FrustumUsesFrameParamsCamera) {
    auto policy_ptr = loom::createFrustumCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f)};

    loom::FrameParams reversed = makeCamera();
    reversed.view_matrix =
        glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, reversed, visible);

    EXPECT_TRUE(visible.empty());
}

TEST(CullPolicy, FrustumKeepsInvalidBounds) {
    auto policy_ptr = loom::createFrustumCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {loom::RenderItem{}};

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    ASSERT_EQ(visible.size(), 1u);
    EXPECT_EQ(visible[0], 0u);
}

TEST(CullPolicy, GpuFallsBackToFrustumWithoutBackend) {
    auto policy_ptr = loom::createGpuCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f),
                                           makeItem(100.0f, -2.0f)};

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    ASSERT_EQ(visible.size(), 1u);
    EXPECT_EQ(visible[0], 0u);
    EXPECT_STREQ(policy.name(), "GpuCullPolicy");

    loom::GpuCullResult result;
    EXPECT_FALSE(policy.gpuResult(result));
    EXPECT_FALSE(result.valid);
}

TEST(CullPolicy, DoesNotModifyInput) {
    auto policy_ptr = loom::createFrustumCullPolicy();
    ASSERT_TRUE(policy_ptr);
    loom::CullPolicy& policy = *policy_ptr;
    std::vector<loom::RenderItem> items = {makeItem(0.0f, -2.0f)};
    const loom::BoundingBox before = items[0].bounds;

    loom::detail::FrameContextState state;
    auto frame = loom::detail::ResourceFactory::makeFrameContext(state);
    std::vector<uint32_t> visible;
    policy.cull(items, frame, makeCamera(), visible);

    EXPECT_EQ(items[0].bounds.min, before.min);
    EXPECT_EQ(items[0].bounds.max, before.max);
    EXPECT_EQ(visible.size(), 1u);
}
