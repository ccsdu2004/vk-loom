#include <loom/MeshData.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_set>

namespace loom {
namespace {

constexpr float kBoundsEpsilon = 1e-4f;

class MeshDataBuilder final {
public:
    static void writeVec2(std::byte* destination, const glm::vec2& value) {
    std::memcpy(destination, &value.x, sizeof(float));
    std::memcpy(destination + sizeof(float), &value.y, sizeof(float));
}

    static void writeVec3(std::byte* destination, const glm::vec3& value) {
    std::memcpy(destination, &value.x, sizeof(float));
    std::memcpy(destination + sizeof(float), &value.y, sizeof(float));
    std::memcpy(destination + 2 * sizeof(float), &value.z, sizeof(float));
}

    static void writeVec4(std::byte* destination, const glm::vec4& value) {
    std::memcpy(destination, &value.x, sizeof(float));
    std::memcpy(destination + sizeof(float), &value.y, sizeof(float));
    std::memcpy(destination + 2 * sizeof(float), &value.z, sizeof(float));
    std::memcpy(destination + 3 * sizeof(float), &value.w, sizeof(float));
}

    static bool closeEnough(float a, float b) {
    const float scale = std::max({1.0f, std::fabs(a), std::fabs(b)});
    return std::fabs(a - b) <= kBoundsEpsilon * scale;
}

    static bool validateBounds(const VertexLayout& layout,
                    std::span<const std::byte> vertex_data,
                    const BoundingBox& local_bounds) {
    const VertexAttribute* position = nullptr;
    for (const VertexAttribute& attribute : layout.attributes) {
        if (attribute.location == 0 && attribute.format == VertexFormat::FLOAT3) {
            position = &attribute;
            break;
        }
    }
    if (position == nullptr) {
        return true;
    }

    const BoundingBox computed = detail::computeBoundsFromVertices(vertex_data, layout);
    if (!computed.isValid() && !local_bounds.isValid()) {
        return true;
    }
    if (!computed.isValid() || !local_bounds.isValid()) {
        return false;
    }
    return closeEnough(computed.min.x, local_bounds.min.x) &&
           closeEnough(computed.min.y, local_bounds.min.y) &&
           closeEnough(computed.min.z, local_bounds.min.z) &&
           closeEnough(computed.max.x, local_bounds.max.x) &&
           closeEnough(computed.max.y, local_bounds.max.y) &&
           closeEnough(computed.max.z, local_bounds.max.z);
}

    static MeshData makePositionOnly(std::span<const glm::vec3> positions) {
    MeshData result;
    result.layout.stride = 12;
    result.layout.attributes = {{0, VertexFormat::FLOAT3, 0}};
    result.vertex_data.resize(positions.size() * result.layout.stride);

    for (std::size_t i = 0; i < positions.size(); ++i) {
        writeVec3(result.vertex_data.data() + i * result.layout.stride, positions[i]);
    }
    result.local_bounds = BoundingBox::fromPositions(positions);
    return result;
}

};

}  // namespace

uint32_t formatSize(VertexFormat format) noexcept {
    switch (format) {
        case VertexFormat::FLOAT1: return 4;
        case VertexFormat::FLOAT2: return 8;
        case VertexFormat::FLOAT3: return 12;
        case VertexFormat::FLOAT4: return 16;
        case VertexFormat::UNORM8_1:
        case VertexFormat::SNORM8_1:
        case VertexFormat::UINT8_1: return 1;
        case VertexFormat::UNORM8_2:
        case VertexFormat::SNORM8_2:
        case VertexFormat::UINT8_2: return 2;
        case VertexFormat::UNORM8_4:
        case VertexFormat::SNORM8_4:
        case VertexFormat::UINT8_4:
        case VertexFormat::UINT10_10_10_2: return 4;
        case VertexFormat::UNORM16_1:
        case VertexFormat::UINT16_1: return 2;
        case VertexFormat::UNORM16_2:
        case VertexFormat::UINT16_2: return 4;
        case VertexFormat::UNORM16_4:
        case VertexFormat::UINT16_4:
        case VertexFormat::UINT32_2: return 8;
        case VertexFormat::UINT32_1: return 4;
        case VertexFormat::UINT32_3: return 12;
        case VertexFormat::UINT32_4: return 16;
    }
    return 0;
}

Expected<void, Error> MeshData::validate() const {
    if (layout.attributes.empty()) {
        return Error{Error::Code::InvalidMeshLayout, "vertex layout has no attributes"};
    }
    if (layout.stride == 0) {
        return Error{Error::Code::InvalidMeshStride, "vertex stride is zero"};
    }
    if (vertex_data.size() % layout.stride != 0) {
        return Error{Error::Code::InvalidMeshStride,
                     "vertex data size is not a multiple of stride"};
    }

    std::unordered_set<uint32_t> locations;
    for (const VertexAttribute& attribute : layout.attributes) {
        const uint32_t size = formatSize(attribute.format);
        if (size == 0) {
            return Error{Error::Code::InvalidMeshLayout, "unknown vertex format"};
        }
        if (attribute.offset > layout.stride || size > layout.stride - attribute.offset) {
            return Error{Error::Code::InvalidMeshLayout,
                         "attribute exceeds vertex stride"};
        }
        if (!locations.insert(attribute.location).second) {
            return Error{Error::Code::InvalidMeshLayout,
                         "duplicate vertex attribute location"};
        }
    }

    const uint32_t vertex_count =
        static_cast<uint32_t>(vertex_data.size() / layout.stride);
    for (uint32_t index : indices) {
        if (index >= vertex_count) {
            return Error{Error::Code::InvalidMeshIndexRange,
                         "index " + std::to_string(index) + " is out of range"};
        }
    }

    if (!MeshDataBuilder::validateBounds(layout, vertex_data, local_bounds)) {
        return Error{Error::Code::InvalidMeshBoundsMismatch,
                     "local bounds do not match vertex data"};
    }

    return {};
}

namespace detail {

BoundingBox computeBoundsFromVertices(std::span<const std::byte> vertex_data,
                                      const VertexLayout& layout) {
    const VertexAttribute* position = nullptr;
    for (const VertexAttribute& attribute : layout.attributes) {
        if (attribute.location == 0 && attribute.format == VertexFormat::FLOAT3) {
            position = &attribute;
            break;
        }
    }
    if (position == nullptr || layout.stride == 0) {
        return {};
    }
    if (position->offset > layout.stride || 12 > layout.stride - position->offset) {
        return {};
    }

    BoundingBox box;
    const std::size_t vertex_count = vertex_data.size() / layout.stride;
    for (std::size_t i = 0; i < vertex_count; ++i) {
        const std::byte* source =
            vertex_data.data() + i * layout.stride + position->offset;
        glm::vec3 point;
        std::memcpy(&point.x, source, sizeof(float));
        std::memcpy(&point.y, source + sizeof(float), sizeof(float));
        std::memcpy(&point.z, source + 2 * sizeof(float), sizeof(float));
        box.min = glm::min(box.min, point);
        box.max = glm::max(box.max, point);
    }
    return box;
}

}  // namespace detail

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
