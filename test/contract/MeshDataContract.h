#pragma once

#include <gtest/gtest.h>

#include <loom/MeshData.h>

#include <cstring>
#include <span>

namespace {

loom::MeshData makeTriangleData() {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    return loom::mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));
}

}  // namespace

TEST(MeshData, MeshDataRejectsUnalignedStride) {
    loom::MeshData data;
    data.layout.stride = 12;
    data.layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};
    data.vertex_data.resize(10);

    const auto result = data.validate();
    ASSERT_TRUE(!result);
    ASSERT_TRUE(result.error().code == loom::Error::Code::InvalidMeshStride);
}

TEST(MeshData, MeshDataRejectsOutOfRangeIndex) {
    loom::MeshData data = makeTriangleData();
    data.indices = {3};

    const auto result = data.validate();
    ASSERT_TRUE(!result);
    ASSERT_TRUE(result.error().code == loom::Error::Code::InvalidMeshIndexRange);
}

TEST(MeshData, MeshDataFromPositionsValidates) {
    const loom::MeshData data = makeTriangleData();

    ASSERT_TRUE(static_cast<bool>(data.validate()));
    ASSERT_TRUE(data.layout.stride == 12);
    ASSERT_TRUE(data.vertex_data.size() == 36);
    ASSERT_TRUE(data.local_bounds.isValid());
}

TEST(MeshData, TryFromPositionsReportsSizeMismatch) {
    const glm::vec3 positions[2] = {
        {0.0f, 0.0f, 0.0f},
        {1.0f, 0.0f, 0.0f},
    };
    const glm::vec3 normals[1] = {{0.0f, 1.0f, 0.0f}};

    const auto result = loom::mesh_data::tryFromPositionsNormals(
        std::span<const glm::vec3>(positions, 2),
        std::span<const glm::vec3>(normals, 1));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMeshLayout);
}

TEST(MeshData, TryFromPositionsReturnsValidMesh) {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };

    const auto result = loom::mesh_data::tryFromPositions(
        std::span<const glm::vec3>(positions, 3));
    ASSERT_TRUE(result);
    EXPECT_TRUE(static_cast<bool>(result->validate()));
    EXPECT_TRUE(result->local_bounds.isValid());
}

TEST(MeshData, ZeroCopyWhenSizeMatches) {
    struct Vertex {
        float x;
        float y;
        float z;
    };

    const Vertex vertices[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    loom::VertexLayout layout;
    layout.stride = 12;
    layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};

    const loom::MeshData data =
        loom::mesh_data::fromInterleaved(std::span<const Vertex>(vertices, 3), layout);

    ASSERT_TRUE(data.vertex_data.size() == sizeof(vertices));
    ASSERT_TRUE(std::memcmp(data.vertex_data.data(), vertices, sizeof(vertices)) == 0);
}

TEST(MeshData, EmptyWhenSizeExceedsStride) {
    struct Vertex {
        float x;
        float y;
        float z;
        float w;
    };

    const Vertex vertices[1] = {{0.0f, 0.0f, 0.0f, 1.0f}};
    loom::VertexLayout layout;
    layout.stride = 12;
    layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};

    const loom::MeshData data =
        loom::mesh_data::fromInterleaved(std::span<const Vertex>(vertices, 1), layout);

    ASSERT_TRUE(data.vertex_data.empty());
    ASSERT_TRUE(data.layout.stride == 0);
}

TEST(MeshData, TryFromInterleavedReportsStrideError) {
    struct Vertex {
        float x;
        float y;
        float z;
        float w;
    };

    const Vertex vertices[1] = {{0.0f, 0.0f, 0.0f, 1.0f}};
    loom::VertexLayout layout;
    layout.stride = 12;
    layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};

    const auto result = loom::mesh_data::tryFromInterleaved(
        std::span<const Vertex>(vertices, 1), layout);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMeshStride);
}

TEST(MeshData, TryFromInterleavedIndexedReportsIndexRange) {
    struct Vertex {
        float x;
        float y;
        float z;
    };

    const Vertex vertices[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    const uint32_t indices[3] = {0, 1, 3};
    loom::VertexLayout layout;
    layout.stride = 12;
    layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};

    const auto result = loom::mesh_data::tryFromInterleavedIndexed(
        std::span<const Vertex>(vertices, 3),
        std::span<const uint32_t>(indices, 3), layout);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMeshIndexRange);
}

TEST(MeshData, TryFromInterleavedReturnsValidMesh) {
    struct Vertex {
        float x;
        float y;
        float z;
    };

    const Vertex vertices[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    const uint32_t indices[3] = {0, 1, 2};
    loom::VertexLayout layout;
    layout.stride = 12;
    layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};

    const auto result = loom::mesh_data::tryFromInterleavedIndexed(
        std::span<const Vertex>(vertices, 3),
        std::span<const uint32_t>(indices, 3), layout);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->indices.size(), 3u);
    EXPECT_TRUE(result->local_bounds.isValid());
}
