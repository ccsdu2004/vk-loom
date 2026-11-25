#pragma once

#include <loom/MeshData.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>

namespace loom {

// Internal writer/validator used by mesh_data factories. Kept private so the
// public MeshData contract does not expose byte-layout helpers.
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

    static bool validateBounds(const VertexLayout& layout,
                               std::span<const std::byte> vertex_data,
                               const BoundingBox& local_bounds) {
        const VertexAttribute* position = nullptr;
        for (const VertexAttribute& attribute : layout.attributes) {
            if (attribute.location == 0 &&
                attribute.format == VertexFormat::FLOAT3) {
                position = &attribute;
                break;
            }
        }
        if (position == nullptr) {
            return true;
        }

        const BoundingBox computed =
            detail::computeBoundsFromVertices(vertex_data, layout);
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
            writeVec3(result.vertex_data.data() + i * result.layout.stride,
                      positions[i]);
        }
        result.local_bounds = BoundingBox::fromPositions(positions);
        return result;
    }

private:
    static bool closeEnough(float a, float b) {
        const float scale = std::max({1.0f, std::fabs(a), std::fabs(b)});
        return std::fabs(a - b) <= kBoundsEpsilon * scale;
    }

    static constexpr float kBoundsEpsilon = 1e-4f;
};

}  // namespace loom
