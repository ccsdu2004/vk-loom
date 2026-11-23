#pragma once

#include <gtest/gtest.h>

#include <loom/import/Import.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string graphAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(GltfSceneGraphImporter, MissingFileReturnsNotFound) {
    auto result = loom::importGltfSceneGraph(graphAsset("missing.glb"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::ImportErrorCode::FileNotFound);
}

TEST(GltfSceneGraphImporter, PreservesNodeHierarchyAndLocalTransforms) {
    auto result =
        loom::importGltfSceneGraph(graphAsset("node_hierarchy.glb"));
    ASSERT_TRUE(result);

    ASSERT_EQ(result->nodes.size(), 3u);
    ASSERT_EQ(result->roots.size(), 1u);
    EXPECT_EQ(result->roots[0], 0);
    EXPECT_EQ(result->nodes[0].children.size(), 2u);
    EXPECT_EQ(result->nodes[1].parent, 0);
    EXPECT_EQ(result->nodes[2].parent, 0);
    EXPECT_EQ(result->nodes[1].mesh, 0);
    EXPECT_FLOAT_EQ(result->nodes[1].local_transform[3][0], -1.0f);
    EXPECT_FLOAT_EQ(result->nodes[2].local_transform[3][0], 1.0f);

    ASSERT_EQ(result->meshes.size(), 1u);
    ASSERT_EQ(result->meshes[0].primitives.size(), 1u);
    EXPECT_EQ(result->meshes[0].primitives[0].material, -1);
    EXPECT_EQ(result->meshes[0].mesh.indices.size(), 3u);
    EXPECT_TRUE(result->meshes[0].mesh.validate());
}
