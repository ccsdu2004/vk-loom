#include <loom/MeshData.h>

#include <loom/internal/MeshDataBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_set>

namespace loom {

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

}  // namespace loom
