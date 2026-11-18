#pragma once

#include <gtest/gtest.h>

#include <loom_ext/world/World.h>

TEST(ExtensionLibraries, WorldHeightFieldAndChunk) {
    loom::world::HeightField field =
        loom::world::HeightField::generate(
            glm::dvec3(100.0, 0.0, 200.0), 1.0, 4, 4,
            [](double x, double z) {
                return (x - 100.0) + 2.0 * (z - 200.0);
            });
    EXPECT_TRUE(field.valid());
    EXPECT_DOUBLE_EQ(field.heightAt(101.0, 201.0), 3.0);
    const glm::dvec3 normal = field.normalAt(101.0, 201.0);
    EXPECT_LT(normal.y, 1.0);

    const loom::MeshData chunk = loom::world::buildTerrainChunk(
        field,
        loom::world::TerrainChunkDesc{
            .start_x = 0, .start_z = 0, .segments_x = 2,
            .segments_z = 2},
        glm::dvec3(100.0, 0.0, 200.0));
    ASSERT_TRUE(static_cast<bool>(chunk.validate()));
    EXPECT_EQ(chunk.indices.size(), 24u);
    EXPECT_EQ(chunk.layout.stride, 32u);
}

TEST(ExtensionLibraries, WorldWrapsSceneExtraction) {
    loom::world::World world;
    world.setHeightField(loom::world::HeightField::generate(
        glm::dvec3(0.0), 1.0, 2, 2, [](double, double) { return 0.0; }));
    const auto entity = world.scene().create();
    loom::scene::Transform transform;
    transform.translation = glm::dvec3(5.0, 1.0, 0.0);
    world.scene().setTransform(entity, transform);
    world.scene().updateWorldTransforms();

    std::vector<loom::RenderItem> items;
    world.extractRenderItems(items, glm::dvec3(5.0, 0.0, 0.0));
    EXPECT_TRUE(items.empty());
}

TEST(ExtensionLibraries, WorldCubeSphereGeneration) {
    const glm::dvec3 center = loom::world::cubeSphereDirection(
        loom::world::CubeFace::PositiveZ, 0.5, 0.5);
    EXPECT_NEAR(center.z, 1.0, 1e-6);

    const glm::dvec2 uv = loom::world::cubeSphereTexcoord(center);
    EXPECT_GE(uv.x, 0.0f);
    EXPECT_LE(uv.x, 1.0f);
    EXPECT_GE(uv.y, 0.0f);
    EXPECT_LE(uv.y, 1.0f);

    const loom::MeshData sphere = loom::world::buildCubeSphere(
        loom::world::CubeSphereDesc{
            .segments = 8, .radius = 2.0, .render_origin = glm::dvec3(0.0)});
    ASSERT_TRUE(static_cast<bool>(sphere.validate()));
    EXPECT_EQ(sphere.indices.size(), 6u * 8u * 8u * 6u);
}

TEST(ExtensionLibraries, WorldCubeSphereChunksAndPatches) {
    const auto height = [](const glm::dvec3& direction) {
        return 0.1 * direction.y;
    };
    const loom::MeshData chunk = loom::world::buildCubeSphereChunk(
        loom::world::CubeSphereChunkDesc{
            .face = loom::world::CubeFace::PositiveZ,
            .segments = 4,
            .radius = 1.0,
            .height_scale = 1.0,
            .skirt_depth = 0.05,
        },
        height);
    ASSERT_TRUE(static_cast<bool>(chunk.validate()));
    EXPECT_GT(chunk.indices.size(), 4u * 4u * 6u);

    const loom::MeshData patches =
        loom::world::buildCubeSpherePatchMesh(
            loom::world::CubeSpherePatchMeshDesc{
                .face = loom::world::CubeFace::PositiveZ,
                .divisions = 2,
                .radius = 1.0,
                .height_scale = 1.0,
            },
            height);
    ASSERT_TRUE(static_cast<bool>(patches.validate()));
    EXPECT_TRUE(patches.indices.empty());
    EXPECT_EQ(patches.vertex_data.size(),
              static_cast<size_t>(2 * 2 * 4) * patches.layout.stride);
}
