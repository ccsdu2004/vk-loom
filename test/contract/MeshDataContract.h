#pragma once

#include "TestFramework.h"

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

LOOM_TEST(MeshDataRejectsUnalignedStride) {
    loom::MeshData data;
    data.layout.stride = 12;
    data.layout.attributes = {{0, loom::VertexFormat::FLOAT3, 0}};
    data.vertex_data.resize(10);

    const auto result = data.validate();
    LOOM_CHECK(!result);
    LOOM_CHECK(result.error().code == loom::Error::Code::InvalidMeshStride);
}

LOOM_TEST(MeshDataRejectsOutOfRangeIndex) {
    loom::MeshData data = makeTriangleData();
    data.indices = {3};

    const auto result = data.validate();
    LOOM_CHECK(!result);
    LOOM_CHECK(result.error().code == loom::Error::Code::InvalidMeshIndexRange);
}

LOOM_TEST(MeshDataFromPositionsValidates) {
    const loom::MeshData data = makeTriangleData();

    LOOM_CHECK(static_cast<bool>(data.validate()));
    LOOM_CHECK(data.layout.stride == 12);
    LOOM_CHECK(data.vertex_data.size() == 36);
    LOOM_CHECK(data.local_bounds.isValid());
}

LOOM_TEST(ZeroCopyWhenSizeMatches) {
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

    LOOM_CHECK(data.vertex_data.size() == sizeof(vertices));
    LOOM_CHECK(std::memcmp(data.vertex_data.data(), vertices, sizeof(vertices)) == 0);
}

LOOM_TEST(EmptyWhenSizeExceedsStride) {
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

    LOOM_CHECK(data.vertex_data.empty());
    LOOM_CHECK(data.layout.stride == 0);
}
