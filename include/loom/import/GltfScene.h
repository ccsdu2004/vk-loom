#pragma once

#include <loom/import/GltfTypes.h>
#include <loom/import/ImportError.h>

#include <string>

namespace loom {

// Material-aware scene import. Geometry is merged into GltfSceneData::mesh in
// node order, with primitive ranges indexing into materials.
Expected<GltfSceneData, ImportError> importGltfScene(const std::string& path);

}  // namespace loom
