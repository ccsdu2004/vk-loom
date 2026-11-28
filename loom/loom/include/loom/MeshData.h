#pragma once

#include <loom/Export.h>

#include <loom/BoundingBox.h>
#include <loom/Error.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace loom {

enum class VertexFormat : uint8_t {
    FLOAT1, FLOAT2, FLOAT3, FLOAT4,
    UNORM8_1, UNORM8_2, UNORM8_4,
    UNORM16_1, UNORM16_2, UNORM16_4,
    SNORM8_1, SNORM8_2, SNORM8_4,
    UINT8_1, UINT8_2, UINT8_4,
    UINT16_1, UINT16_2, UINT16_4,
    UINT32_1, UINT32_2, UINT32_3, UINT32_4,
    UINT10_10_10_2,
};

LOOM_API uint32_t formatSize(VertexFormat format) noexcept;

struct LOOM_API VertexAttribute {
    uint32_t     location;
    VertexFormat format;
    uint32_t     offset;
};

enum class VertexInputRate : uint8_t {
    PerVertex,
    PerInstance,
};

struct LOOM_API VertexLayout {
    uint32_t                     stride;
    std::vector<VertexAttribute> attributes;
    VertexInputRate              input_rate = VertexInputRate::PerVertex;
};

struct LOOM_API MeshData {
    std::vector<std::byte> vertex_data;
    std::vector<uint32_t>  indices;
    VertexLayout           layout;
    BoundingBox            local_bounds;

    Expected<void, Error> validate() const;
};

namespace detail {

LOOM_API BoundingBox computeBoundsFromVertices(std::span<const std::byte> vertex_data,
                                      const VertexLayout& layout);

}  // namespace detail

namespace mesh_data {

// Convenience builders return an empty MeshData on failure. Use the try*
// variants when the failure reason matters.
LOOM_API MeshData fromPositions(std::span<const glm::vec3> positions);
LOOM_API Expected<MeshData, Error> tryFromPositions(
    std::span<const glm::vec3> positions);

LOOM_API MeshData fromPositionsNormals(std::span<const glm::vec3> positions,
                              std::span<const glm::vec3> normals);
LOOM_API Expected<MeshData, Error> tryFromPositionsNormals(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals);

LOOM_API MeshData fromPositionsTexcoords(std::span<const glm::vec3> positions,
                                std::span<const glm::vec2> texcoords);
LOOM_API Expected<MeshData, Error> tryFromPositionsTexcoords(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec2> texcoords);

LOOM_API MeshData fromPositionsNormalsTexcoords(std::span<const glm::vec3> positions,
                                       std::span<const glm::vec3> normals,
                                       std::span<const glm::vec2> texcoords);
LOOM_API Expected<MeshData, Error> tryFromPositionsNormalsTexcoords(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals,
    std::span<const glm::vec2> texcoords);

LOOM_API MeshData fromPositionsNormalsTexcoordsTangents(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals,
    std::span<const glm::vec2> texcoords,
    std::span<const glm::vec4> tangents);
LOOM_API Expected<MeshData, Error> tryFromPositionsNormalsTexcoordsTangents(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals,
    std::span<const glm::vec2> texcoords,
    std::span<const glm::vec4> tangents);

template <typename V>
Expected<MeshData, Error> tryFromInterleaved(std::span<const V> vertices,
                                             VertexLayout layout);

template <typename V>
Expected<MeshData, Error> tryFromInterleavedIndexed(
    std::span<const V> vertices, std::span<const uint32_t> indices,
    VertexLayout layout);

template <typename V>
MeshData fromInterleaved(std::span<const V> vertices, VertexLayout layout);

template <typename V>
MeshData fromInterleavedIndexed(std::span<const V> vertices,
                                std::span<const uint32_t> indices,
                                VertexLayout layout);

}  // namespace mesh_data

template <typename V>
Expected<MeshData, Error> mesh_data::tryFromInterleaved(
    std::span<const V> vertices, VertexLayout layout) {
    static_assert(std::is_trivially_copyable_v<V>,
                  "tryFromInterleaved requires a trivially copyable vertex type");

    MeshData result;
    result.layout = std::move(layout);

    if (result.layout.stride == 0) {
        return Error{Error::Code::InvalidMeshStride,
                     "vertex stride is zero"};
    }
    if (sizeof(V) > result.layout.stride) {
        return Error{Error::Code::InvalidMeshStride,
                     "vertex type exceeds the declared stride"};
    }

    result.vertex_data.resize(vertices.size() * result.layout.stride);

    if (sizeof(V) == result.layout.stride) {
        if (!vertices.empty()) {
            std::memcpy(result.vertex_data.data(), vertices.data(),
                        result.vertex_data.size());
        }
    } else {
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            std::memcpy(result.vertex_data.data() + i * result.layout.stride,
                        &vertices[i], sizeof(V));
        }
    }

    result.local_bounds =
        detail::computeBoundsFromVertices(result.vertex_data, result.layout);

    if (auto valid = result.validate(); !valid) {
        return valid.error();
    }
    return result;
}

template <typename V>
Expected<MeshData, Error> mesh_data::tryFromInterleavedIndexed(
    std::span<const V> vertices, std::span<const uint32_t> indices,
    VertexLayout layout) {
    auto result = tryFromInterleaved(vertices, std::move(layout));
    if (!result) {
        return result.error();
    }
    result->indices.assign(indices.begin(), indices.end());
    if (auto valid = result->validate(); !valid) {
        return valid.error();
    }
    return result;
}

template <typename V>
MeshData mesh_data::fromInterleaved(std::span<const V> vertices,
                                    VertexLayout layout) {
    auto result = tryFromInterleaved(vertices, std::move(layout));
    return result ? std::move(*result) : MeshData{};
}

template <typename V>
MeshData mesh_data::fromInterleavedIndexed(
    std::span<const V> vertices, std::span<const uint32_t> indices,
    VertexLayout layout) {
    auto result = tryFromInterleavedIndexed(vertices, indices,
                                            std::move(layout));
    return result ? std::move(*result) : MeshData{};
}

}  // namespace loom
