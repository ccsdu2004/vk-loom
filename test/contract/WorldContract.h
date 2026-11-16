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
