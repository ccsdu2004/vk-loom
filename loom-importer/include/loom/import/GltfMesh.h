#pragma once

#include <loom/MeshData.h>
#include <loom/import/GltfTypes.h>
#include <loom/import/ImportError.h>

#include <string>

namespace loom {

// Imports a .glb or .gltf file into one indexed, interleaved MeshData with
// position (location 0) and normal (location 1) attributes, plus an optional
// texture-coordinate attribute (location 2) when `import_texcoords` is set.
// All mesh primitives reachable from the default scene are merged in node
// order. Skinning, animations, materials, and images are not imported.
Expected<MeshData, ImportError> importGLTF(
    const std::string& path, const GltfImportOptions& options = {});

// Canonical-style alias. Lower-level entry point preserved above.
inline Expected<MeshData, ImportError> importGltf(
    const std::string& path, const GltfImportOptions& options = {}) {
    return importGLTF(path, options);
}

}  // namespace loom
