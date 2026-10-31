#pragma once

#include "TestFramework.h"

#include <loom/builtin/Meshes.h>

#include <span>

LOOM_TEST(TriangleEquivalentToFromPositions) {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };

    const loom::MeshData expected =
        loom::mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));
    const loom::MeshData actual = loom::builtin::meshes::triangle();

    LOOM_CHECK(actual.layout.stride == expected.layout.stride);
    LOOM_CHECK(actual.vertex_data == expected.vertex_data);
    LOOM_CHECK(actual.local_bounds.min == expected.local_bounds.min);
    LOOM_CHECK(actual.local_bounds.max == expected.local_bounds.max);
}

LOOM_TEST(CubeHasPerFaceNormals) {
    const loom::MeshData cube = loom::builtin::meshes::cube();

    LOOM_CHECK(static_cast<bool>(cube.validate()));
    LOOM_CHECK(cube.vertex_data.size() == 24 * 24);
    LOOM_CHECK(cube.indices.size() == 36);
    LOOM_CHECK(cube.layout.stride == 24);
}
