#pragma once

#include <loom/import/GltfTypes.h>
#include <loom/import/ImportError.h>

#include <string>

namespace loom {

// Preserves the glTF node hierarchy; node meshes remain in local space and
// reference primitives by index.
Expected<GltfSceneGraphData, ImportError> importGltfSceneGraph(
    const std::string& path);

}  // namespace loom
