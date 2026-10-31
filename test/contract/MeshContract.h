#pragma once

#include <gtest/gtest.h>

#include <loom/Mesh.h>
#include <loom/MeshData.h>
#include <loom/internal/ResourceFactory.h>

#include <glm/glm.hpp>

#include <span>

TEST(Mesh, CountsAndBoundsMatchMeshData) {
    const glm::vec3 positions[3] = {
        {-0.5f, -0.5f, 0.0f},
        {0.5f, -0.5f, 0.0f},
        {0.0f, 0.5f, 0.0f},
    };
    loom::MeshData data =
        loom::mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));

    auto mesh = loom::detail::ResourceFactory::makeMesh(data);
    ASSERT_TRUE(mesh);
    EXPECT_EQ((*mesh)->vertexCount(), 3u);
    EXPECT_EQ((*mesh)->indexCount(), 0u);
    EXPECT_FLOAT_EQ((*mesh)->localBounds().min.x, -0.5f);
    EXPECT_FLOAT_EQ((*mesh)->localBounds().min.y, -0.5f);
    EXPECT_FLOAT_EQ((*mesh)->localBounds().max.x, 0.5f);
    EXPECT_FLOAT_EQ((*mesh)->localBounds().max.y, 0.5f);
}

TEST(Mesh, RejectsInvalidMeshData) {
    loom::MeshData data;
    data.layout.stride = 7;
    data.layout.attributes = {{0, loom::VertexFormat::FLOAT1, 0}};
    data.vertex_data.resize(8);

    auto mesh = loom::detail::ResourceFactory::makeMesh(data);
    ASSERT_FALSE(mesh);
    EXPECT_EQ(mesh.error().code, loom::Error::Code::InvalidMeshStride);
}
