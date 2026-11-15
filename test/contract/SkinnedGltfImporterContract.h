#pragma once

#include <gtest/gtest.h>

#include <loom/import/SkinnedGltf.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string skinnedAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(SkinnedGltfImporter, MissingFileReturnsNotFound) {
    auto result = loom::importSkinnedGLTF(skinnedAsset("missing_skinned.glb"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::MeshFileNotFound);
}

TEST(SkinnedGltfImporter, ImportsJointsAndAnimation) {
    auto result =
        loom::importSkinnedGLTF(skinnedAsset("skinned_triangle.glb"));
    ASSERT_TRUE(result);

    EXPECT_EQ(result->mesh.indices.size(), 3u);
    EXPECT_EQ(result->mesh.layout.stride, 52u);
    ASSERT_EQ(result->mesh.layout.attributes.size(), 5u);
    EXPECT_EQ(result->mesh.layout.attributes[3].format,
              loom::VertexFormat::UINT8_4);
    EXPECT_EQ(result->mesh.layout.attributes[4].format,
              loom::VertexFormat::FLOAT4);
    EXPECT_FALSE(result->has_base_color_texture);
    EXPECT_EQ(result->base_color_factor, glm::vec4(1.0f));
    EXPECT_EQ(result->joints.size(), 1u);
    EXPECT_EQ(result->inverse_bind_matrices.size(), 1u);
    ASSERT_EQ(result->animations.size(), 1u);
    EXPECT_EQ(result->animations[0].name, "idle");
    EXPECT_NEAR(result->animations[0].duration, 1.0f, 1e-5f);
    ASSERT_EQ(result->animations[0].samplers.size(), 1u);
    EXPECT_EQ(result->animations[0].samplers[0].node, 0);
    EXPECT_EQ(result->animations[0].samplers[0].path,
              loom::SkinnedGltfPath::Rotation);
    ASSERT_TRUE(result->mesh.validate());
}
