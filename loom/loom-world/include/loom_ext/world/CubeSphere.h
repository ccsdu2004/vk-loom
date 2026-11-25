#pragma once

#include <loom/MeshData.h>

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>

namespace loom::world {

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
