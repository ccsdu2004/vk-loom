#pragma once

#include <gtest/gtest.h>

#include <loom/import/Obj.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string testAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(MeshImporter, MissingFileReturnsNotFound) {
    auto result = loom::importObj(testAsset("missing.obj"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::MeshFileNotFound);
}

TEST(MeshImporter, ImportsTriangulatedQuad) {
    auto result = loom::importObj(testAsset("quad.obj"));
    ASSERT_TRUE(result);

    const loom::MeshData& mesh = *result;
    EXPECT_EQ(mesh.indices.size(), 6u);
    EXPECT_FALSE(mesh.vertex_data.empty());
    EXPECT_EQ(mesh.layout.stride,
              static_cast<uint32_t>(sizeof(glm::vec3) * 2u));
    ASSERT_EQ(mesh.layout.attributes.size(), 2u);
    EXPECT_TRUE(mesh.local_bounds.isValid());
    ASSERT_TRUE(mesh.validate());
}

TEST(MeshImporter, RejectsPolygonsWhenTriangulationDisabled) {
    loom::ObjImportOptions options;
    options.triangulate = false;

    auto result = loom::importObj(testAsset("quad.obj"), options);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::MeshImportFailed);
}
