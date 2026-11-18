#pragma once

#include <loom/MeshData.h>

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace loom::world {

struct LOOM_WORLD_API HeightField {
    glm::dvec3        origin{0.0};
    double            spacing = 1.0;
    uint32_t          width = 0;
    uint32_t          depth = 0;
    std::vector<double> heights;

    bool valid() const noexcept {
        return width > 0 && depth > 0 &&
               heights.size() == static_cast<std::size_t>(width) * depth;
    }

    template <typename Function>
    static HeightField generate(const glm::dvec3& origin, double spacing,
                                uint32_t width, uint32_t depth,
                                Function&& function) {
        HeightField field;
        field.origin = origin;
        field.spacing = spacing;
        field.width = width;
        field.depth = depth;
        field.heights.resize(static_cast<std::size_t>(width) * depth);
        for (uint32_t z = 0; z < depth; ++z) {
            for (uint32_t x = 0; x < width; ++x) {
                const double wx = origin.x + static_cast<double>(x) * spacing;
                const double wz = origin.z + static_cast<double>(z) * spacing;
                field.heights[static_cast<std::size_t>(z) * width + x] =
                    function(wx, wz);
            }
        }
        return field;
    }

    double heightAt(double x, double z) const noexcept {
        if (!valid()) {
            return origin.y;
        }
        const double local_x = (x - origin.x) / spacing;
        const double local_z = (z - origin.z) / spacing;
        const double clamped_x = std::clamp(local_x, 0.0,
                                            static_cast<double>(width - 1));
        const double clamped_z = std::clamp(local_z, 0.0,
                                            static_cast<double>(depth - 1));
        const auto x0 = static_cast<uint32_t>(clamped_x);
        const auto z0 = static_cast<uint32_t>(clamped_z);
        const auto x1 = std::min(x0 + 1, width - 1);
        const auto z1 = std::min(z0 + 1, depth - 1);
        const double tx = clamped_x - static_cast<double>(x0);
        const double tz = clamped_z - static_cast<double>(z0);
        const auto at = [&](uint32_t px, uint32_t pz) {
            return heights[static_cast<std::size_t>(pz) * width + px];
        };
        return (at(x0, z0) * (1.0 - tx) + at(x1, z0) * tx) * (1.0 - tz) +
               (at(x0, z1) * (1.0 - tx) + at(x1, z1) * tx) * tz +
               origin.y;
    }

    glm::dvec3 normalAt(double x, double z) const noexcept {
        if (!valid()) {
            return glm::dvec3(0.0, 1.0, 0.0);
        }
        const double dx =
            (heightAt(x + spacing, z) - heightAt(x - spacing, z)) /
            (2.0 * spacing);
        const double dz =
            (heightAt(x, z + spacing) - heightAt(x, z - spacing)) /
            (2.0 * spacing);
        return glm::normalize(glm::dvec3(-dx, 1.0, -dz));
    }
};

struct TerrainChunkDesc {
    uint32_t start_x = 0;
    uint32_t start_z = 0;
    uint32_t segments_x = 1;
    uint32_t segments_z = 1;
    double   skirt_depth = 0.0;
};

LOOM_WORLD_API inline MeshData buildTerrainChunk(const HeightField& field,
                                  const TerrainChunkDesc& desc,
                                  const glm::dvec3& render_origin) {
    if (!field.valid() || desc.segments_x == 0 || desc.segments_z == 0 ||
        desc.start_x + desc.segments_x >= field.width ||
        desc.start_z + desc.segments_z >= field.depth) {
        return {};
    }

    const uint32_t cols = desc.segments_x + 1;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    positions.reserve(static_cast<std::size_t>(cols) * (desc.segments_z + 1));
    normals.reserve(positions.capacity());
    texcoords.reserve(positions.capacity());

    const double uv_width =
        static_cast<double>(field.width - 1) * field.spacing;
    const double uv_depth =
        static_cast<double>(field.depth - 1) * field.spacing;

    for (uint32_t z = 0; z <= desc.segments_z; ++z) {
        for (uint32_t x = 0; x <= desc.segments_x; ++x) {
            const uint32_t sx = desc.start_x + x;
            const uint32_t sz = desc.start_z + z;
            const double wx = field.origin.x +
                              static_cast<double>(sx) * field.spacing;
            const double wz = field.origin.z +
                              static_cast<double>(sz) * field.spacing;
            const double wy = field.heightAt(wx, wz);
            positions.emplace_back(
                static_cast<float>(wx - render_origin.x),
                static_cast<float>(wy - render_origin.y),
                static_cast<float>(wz - render_origin.z));
            normals.push_back(glm::vec3(field.normalAt(wx, wz)));
            texcoords.emplace_back(
                static_cast<float>((wx - field.origin.x) / uv_width),
                static_cast<float>((wz - field.origin.z) / uv_depth));
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(static_cast<std::size_t>(desc.segments_x) *
                    desc.segments_z * 6);
    for (uint32_t z = 0; z < desc.segments_z; ++z) {
        for (uint32_t x = 0; x < desc.segments_x; ++x) {
            const uint32_t a = z * cols + x;
            const uint32_t b = a + 1;
            const uint32_t d = a + cols;
            const uint32_t c = d + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    if (desc.skirt_depth > 0.0) {
        const auto add_skirt = [&](const std::vector<uint32_t>& edge) {
            std::vector<uint32_t> bottom;
            bottom.reserve(edge.size());
            for (uint32_t top : edge) {
                glm::vec3 p = positions[top];
                p.y -= static_cast<float>(desc.skirt_depth);
                positions.push_back(p);
                normals.push_back(normals[top]);
                texcoords.push_back(texcoords[top]);
                bottom.push_back(static_cast<uint32_t>(positions.size() - 1));
            }
            for (std::size_t i = 0; i + 1 < edge.size(); ++i) {
                const uint32_t a = edge[i];
                const uint32_t b = edge[i + 1];
                const uint32_t c = bottom[i + 1];
                const uint32_t d = bottom[i];
                const uint32_t quad[6] = {a, b, c, a, c, d};
                indices.insert(indices.end(), quad, quad + 6);
            }
        };
        std::vector<uint32_t> edge;
        edge.reserve(desc.segments_x + 1);
        for (uint32_t x = 0; x <= desc.segments_x; ++x) {
            edge.push_back(x);
        }
        add_skirt(edge);
        edge.clear();
        for (uint32_t x = 0; x <= desc.segments_x; ++x) {
            edge.push_back(static_cast<uint32_t>(desc.segments_z) * cols + x);
        }
        add_skirt(edge);
        edge.clear();
        for (uint32_t z = 0; z <= desc.segments_z; ++z) {
            edge.push_back(z * cols);
        }
        add_skirt(edge);
        edge.clear();
        for (uint32_t z = 0; z <= desc.segments_z; ++z) {
            edge.push_back(z * cols + desc.segments_x);
        }
        add_skirt(edge);
    }

    MeshData mesh = mesh_data::fromPositionsNormalsTexcoords(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals),
        std::span<const glm::vec2>(texcoords));
    mesh.indices = std::move(indices);
    return mesh;
}

}  // namespace loom::world
