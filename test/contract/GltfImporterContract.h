#pragma once

#include <gtest/gtest.h>

#include <loom/import/Import.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string gltfTestAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(GltfImporter, MissingFileReturnsNotFound) {
    auto result = loom::importGLTF(gltfTestAsset("missing.glb"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::ImportErrorCode::FileNotFound);
}

TEST(GltfImporter, ImportsTriangle) {
    auto result = loom::importGLTF(gltfTestAsset("triangle.glb"));
    ASSERT_TRUE(result);

    const loom::MeshData& mesh = *result;
    EXPECT_EQ(mesh.indices.size(), 3u);
    EXPECT_FALSE(mesh.vertex_data.empty());
    EXPECT_EQ(mesh.layout.stride,
              static_cast<uint32_t>(sizeof(glm::vec3) * 2u));
    ASSERT_EQ(mesh.layout.attributes.size(), 2u);
    EXPECT_TRUE(mesh.local_bounds.isValid());
    EXPECT_NEAR(mesh.local_bounds.min.y, 1.0f, 1e-5f);
    EXPECT_NEAR(mesh.local_bounds.max.y, 2.0f, 1e-5f);
    ASSERT_TRUE(mesh.validate());
}

TEST(GltfImporter, CanSkipNodeTransforms) {
    loom::GltfImportOptions options;
    options.apply_node_transforms = false;

    auto result = loom::importGLTF(gltfTestAsset("triangle.glb"), options);
    ASSERT_TRUE(result);
    EXPECT_NEAR(result->local_bounds.min.y, 0.0f, 1e-5f);
    EXPECT_NEAR(result->local_bounds.max.y, 1.0f, 1e-5f);
    ASSERT_TRUE(result->validate());
}

TEST(GltfImporter, ImportsTexcoordsWhenRequested) {
    loom::GltfImportOptions options;
    options.import_texcoords = true;

    auto result = loom::importGLTF(gltfTestAsset("triangle.glb"), options);
    ASSERT_TRUE(result);

    const loom::MeshData& mesh = *result;
    ASSERT_EQ(mesh.layout.attributes.size(), 3u);
    EXPECT_EQ(mesh.layout.stride,
              static_cast<uint32_t>(sizeof(glm::vec3) * 2u +
                                    sizeof(glm::vec2)));
    EXPECT_EQ(mesh.indices.size(), 3u);
    EXPECT_EQ(mesh.layout.attributes[2].location, 2u);
    EXPECT_EQ(mesh.layout.attributes[2].format,
              loom::VertexFormat::FLOAT2);
    ASSERT_TRUE(mesh.validate());
}
