#pragma once

#include <loom/MeshData.h>

#include <loom_ext/Export.h>
#include <loom_ext/world/HeightField.h>

#include <glm/glm.hpp>

#include <cstdint>

namespace loom::world {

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

}  // namespace loom::world
