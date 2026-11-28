#pragma once

#include <loom/Export.h>

#include <loom/BoundingBox.h>
#include <loom/ResourceHandle.h>

#include <glm/glm.hpp>

#include <cstdint>

namespace loom {

struct LOOM_API RenderItem {
    MeshHandle     mesh;
    MaterialHandle material;
    glm::mat4      world_transform = glm::mat4(1.0f);
    BoundingBox    bounds;
    uint32_t       layer_mask = 0;
    uint64_t       sort_key = 0;
    uint32_t       custom_data = 0;

    // Optional per-instance vertex stream (MaterialDesc::instance_layout).
    BufferHandle   instance_buffer;
    uint32_t       instance_count = 0;
};

}  // namespace loom
