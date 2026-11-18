#pragma once

#include <loom/MeshData.h>

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace loom::world {

struct LOOM_WORLD_API HeightField {
    glm::dvec3          origin{0.0};
    double              spacing = 1.0;
    uint32_t            width = 0;
    uint32_t            depth = 0;
    std::vector<double> heights;

    bool valid() const noexcept;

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

    double heightAt(double x, double z) const noexcept;

    glm::dvec3 normalAt(double x, double z) const noexcept;
};

struct TerrainChunkDesc {
    uint32_t start_x = 0;
    uint32_t start_z = 0;
    uint32_t segments_x = 1;
    uint32_t segments_z = 1;
    double   skirt_depth = 0.0;
};

LOOM_WORLD_API MeshData buildTerrainChunk(const HeightField& field,
                                          const TerrainChunkDesc& desc,
                                          const glm::dvec3& render_origin);

enum class CubeFace : uint8_t {
    PositiveX,
    NegativeX,
    PositiveY,
    NegativeY,
    PositiveZ,
    NegativeZ,
};

using SphereHeightFunction = std::function<double(const glm::dvec3& direction)>;

// Maps normalized face coordinates (u, v in [0, 1]) to a unit direction.
LOOM_WORLD_API glm::dvec3 cubeSphereDirection(CubeFace face, double u,
                                               double v);

// Equirectangular texture coordinates for a unit direction.
LOOM_WORLD_API glm::dvec2 cubeSphereTexcoord(const glm::dvec3& direction);

struct CubeSphereChunkDesc {
    CubeFace   face = CubeFace::PositiveZ;
    uint32_t   segments = 16;
    double     radius = 1.0;
    double     height_scale = 0.0;
    double     skirt_depth = 0.0;
    glm::dvec3 render_origin{0.0};
};

LOOM_WORLD_API MeshData buildCubeSphereChunk(
    const CubeSphereChunkDesc& desc,
    const SphereHeightFunction& height = {});

struct CubeSphereDesc {
    uint32_t   segments = 32;
    double     radius = 1.0;
    double     height_scale = 0.0;
    glm::dvec3 render_origin{0.0};
};

LOOM_WORLD_API MeshData buildCubeSphere(
    const CubeSphereDesc& desc,
    const SphereHeightFunction& height = {});

// Builds a non-indexed mesh whose vertices are grouped into quad patches
// (four control points per patch) for hardware tessellation.
struct CubeSpherePatchMeshDesc {
    CubeFace   face = CubeFace::PositiveZ;
    uint32_t   divisions = 8;
    double     radius = 1.0;
    double     height_scale = 0.0;
    glm::dvec3 render_origin{0.0};
};

LOOM_WORLD_API MeshData buildCubeSpherePatchMesh(
    const CubeSpherePatchMeshDesc& desc,
    const SphereHeightFunction& height = {});

}  // namespace loom::world
