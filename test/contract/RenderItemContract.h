#pragma once

#include <gtest/gtest.h>

#include <loom/FrameContext.h>
#include <loom/RenderItem.h>

#include <glm/glm.hpp>

#include <type_traits>

TEST(RenderItem, DefaultsAreEmptyAndIdentity) {
    loom::RenderItem item;
    EXPECT_FALSE(item.mesh);
    EXPECT_FALSE(item.material);
    EXPECT_TRUE(item.world_transform == glm::mat4(1.0f));
    EXPECT_FALSE(item.bounds.isValid());
    EXPECT_EQ(item.layer_mask, 0u);
    EXPECT_EQ(item.sort_key, 0u);
    EXPECT_EQ(item.custom_data, 0u);
}

TEST(RenderItem, IsCopyableAndMovable) {
    static_assert(std::is_copy_constructible_v<loom::RenderItem>);
    static_assert(std::is_copy_assignable_v<loom::RenderItem>);
    static_assert(std::is_move_constructible_v<loom::RenderItem>);
    static_assert(std::is_move_assignable_v<loom::RenderItem>);
}

TEST(RenderItem, HandlesAreStronglyTyped) {
    static_assert(!std::is_convertible_v<loom::MeshHandle, loom::MaterialHandle>);
    static_assert(!std::is_convertible_v<loom::MaterialHandle, loom::MeshHandle>);
}

TEST(FrameParams, DefaultsAreIdentity) {
    loom::FrameParams params;
    EXPECT_TRUE(params.view_matrix == glm::mat4(1.0f));
    EXPECT_TRUE(params.projection_matrix == glm::mat4(1.0f));
    EXPECT_EQ(params.camera_position, glm::vec3(0.0f));
    EXPECT_FLOAT_EQ(params.time_seconds, 0.0f);
}

TEST(FrameParams, HoldsCameraData) {
    loom::FrameParams params{};
    params.view_matrix = glm::mat4(1.0f);
    params.projection_matrix = glm::mat4(1.0f);
    params.camera_position = glm::vec3(1.0f, 2.0f, 3.0f);
    params.time_seconds = 1.5f;

    EXPECT_TRUE(params.view_matrix == glm::mat4(1.0f));
    EXPECT_TRUE(params.projection_matrix == glm::mat4(1.0f));
    EXPECT_EQ(params.camera_position, glm::vec3(1.0f, 2.0f, 3.0f));
    EXPECT_FLOAT_EQ(params.time_seconds, 1.5f);
}
