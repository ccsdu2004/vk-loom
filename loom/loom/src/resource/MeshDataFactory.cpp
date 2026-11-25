#include <loom/MeshData.h>

#include <loom/internal/MeshDataBuilder.h>

#include <span>
#include <utility>
#include <vector>

namespace loom {

namespace mesh_data {

Expected<MeshData, Error> tryFromPositions(
    std::span<const glm::vec3> positions) {
    MeshData result = MeshDataBuilder::makePositionOnly(positions);
    if (auto valid = result.validate(); !valid) {
        return valid.error();
    }
    return result;
}

MeshData fromPositions(std::span<const glm::vec3> positions) {
    auto result = tryFromPositions(positions);
    return result ? std::move(*result) : MeshData{};
}

Expected<MeshData, Error> tryFromPositionsNormals(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals) {
    if (positions.size() != normals.size()) {
        return Error{Error::Code::InvalidMeshLayout,
                     "positions and normals must have the same size"};
    }

    MeshData result;
    result.layout.stride = 24;
    result.layout.attributes = {
        {0, VertexFormat::FLOAT3, 0},
        {1, VertexFormat::FLOAT3, 12},
    };
    result.vertex_data.resize(positions.size() * result.layout.stride);

    for (std::size_t i = 0; i < positions.size(); ++i) {
        std::byte* vertex = result.vertex_data.data() + i * result.layout.stride;
        MeshDataBuilder::writeVec3(vertex, positions[i]);
        MeshDataBuilder::writeVec3(vertex + 12, normals[i]);
    }
    result.local_bounds = BoundingBox::fromPositions(positions);

    if (auto valid = result.validate(); !valid) {
        return valid.error();
    }
    return result;
}

MeshData fromPositionsNormals(std::span<const glm::vec3> positions,
                              std::span<const glm::vec3> normals) {
    auto result = tryFromPositionsNormals(positions, normals);
    return result ? std::move(*result) : MeshData{};
}

Expected<MeshData, Error> tryFromPositionsTexcoords(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec2> texcoords) {
    if (positions.size() != texcoords.size()) {
        return Error{Error::Code::InvalidMeshLayout,
                     "positions and texcoords must have the same size"};
    }

    MeshData result;
    result.layout.stride = 20;
    result.layout.attributes = {
        {0, VertexFormat::FLOAT3, 0},
        {1, VertexFormat::FLOAT2, 12},
    };
    result.vertex_data.resize(positions.size() * result.layout.stride);

    for (std::size_t i = 0; i < positions.size(); ++i) {
        std::byte* vertex = result.vertex_data.data() + i * result.layout.stride;
        MeshDataBuilder::writeVec3(vertex, positions[i]);
        MeshDataBuilder::writeVec2(vertex + 12, texcoords[i]);
    }
    result.local_bounds = BoundingBox::fromPositions(positions);

    if (auto valid = result.validate(); !valid) {
        return valid.error();
    }
    return result;
}

MeshData fromPositionsTexcoords(std::span<const glm::vec3> positions,
                                std::span<const glm::vec2> texcoords) {
    auto result = tryFromPositionsTexcoords(positions, texcoords);
    return result ? std::move(*result) : MeshData{};
}

Expected<MeshData, Error> tryFromPositionsNormalsTexcoords(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals,
    std::span<const glm::vec2> texcoords) {
    if (positions.size() != normals.size() ||
        positions.size() != texcoords.size()) {
        return Error{Error::Code::InvalidMeshLayout,
                     "positions, normals and texcoords must have the same "
                     "size"};
    }

    MeshData result;
    result.layout.stride = 32;
    result.layout.attributes = {
        {0, VertexFormat::FLOAT3, 0},
        {1, VertexFormat::FLOAT3, 12},
        {2, VertexFormat::FLOAT2, 24},
    };
    result.vertex_data.resize(positions.size() * result.layout.stride);

    for (std::size_t i = 0; i < positions.size(); ++i) {
        std::byte* vertex = result.vertex_data.data() + i * result.layout.stride;
        MeshDataBuilder::writeVec3(vertex, positions[i]);
        MeshDataBuilder::writeVec3(vertex + 12, normals[i]);
        MeshDataBuilder::writeVec2(vertex + 24, texcoords[i]);
    }
    result.local_bounds = BoundingBox::fromPositions(positions);

    if (auto valid = result.validate(); !valid) {
        return valid.error();
    }
    return result;
}

MeshData fromPositionsNormalsTexcoords(std::span<const glm::vec3> positions,
                                       std::span<const glm::vec3> normals,
                                       std::span<const glm::vec2> texcoords) {
    auto result = tryFromPositionsNormalsTexcoords(positions, normals,
                                                   texcoords);
    return result ? std::move(*result) : MeshData{};
}

Expected<MeshData, Error> tryFromPositionsNormalsTexcoordsTangents(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals,
    std::span<const glm::vec2> texcoords,
    std::span<const glm::vec4> tangents) {
    if (positions.size() != normals.size() ||
        positions.size() != texcoords.size() ||
        positions.size() != tangents.size()) {
        return Error{Error::Code::InvalidMeshLayout,
                     "positions, normals, texcoords and tangents must have "
                     "the same size"};
    }

    MeshData result;
    result.layout.stride = 48;
    result.layout.attributes = {
        {0, VertexFormat::FLOAT3, 0},
        {1, VertexFormat::FLOAT3, 12},
        {2, VertexFormat::FLOAT2, 24},
        {3, VertexFormat::FLOAT4, 32},
    };
    result.vertex_data.resize(positions.size() * result.layout.stride);

    for (std::size_t i = 0; i < positions.size(); ++i) {
        std::byte* vertex = result.vertex_data.data() + i * result.layout.stride;
        MeshDataBuilder::writeVec3(vertex, positions[i]);
        MeshDataBuilder::writeVec3(vertex + 12, normals[i]);
        MeshDataBuilder::writeVec2(vertex + 24, texcoords[i]);
        MeshDataBuilder::writeVec4(vertex + 32, tangents[i]);
    }
    result.local_bounds = BoundingBox::fromPositions(positions);

    if (auto valid = result.validate(); !valid) {
        return valid.error();
    }
    return result;
}

MeshData fromPositionsNormalsTexcoordsTangents(
    std::span<const glm::vec3> positions,
    std::span<const glm::vec3> normals,
    std::span<const glm::vec2> texcoords,
    std::span<const glm::vec4> tangents) {
    auto result = tryFromPositionsNormalsTexcoordsTangents(
        positions, normals, texcoords, tangents);
    return result ? std::move(*result) : MeshData{};
}

}  // namespace mesh_data

}  // namespace loom
