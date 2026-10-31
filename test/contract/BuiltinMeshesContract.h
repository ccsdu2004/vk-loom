#pragma once

#include <gtest/gtest.h>

#include <loom/builtin/Meshes.h>

#include <span>

TEST(BuiltinMeshes, TriangleEquivalentToFromPositions) {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };

    const loom::MeshData expected =
        loom::mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));
    const loom::MeshData actual = loom::builtin::meshes::triangle();

    ASSERT_TRUE(actual.layout.stride == expected.layout.stride);
    ASSERT_TRUE(actual.vertex_data == expected.vertex_data);
    ASSERT_TRUE(actual.local_bounds.min == expected.local_bounds.min);
    ASSERT_TRUE(actual.local_bounds.max == expected.local_bounds.max);
}

TEST(BuiltinMeshes, CubeHasPerFaceNormals) {
    const loom::MeshData cube = loom::builtin::meshes::cube();

    ASSERT_TRUE(static_cast<bool>(cube.validate()));
    ASSERT_TRUE(cube.vertex_data.size() == 24 * 24);
    ASSERT_TRUE(cube.indices.size() == 36);
    ASSERT_TRUE(cube.layout.stride == 24);
}
