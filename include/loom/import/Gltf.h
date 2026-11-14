#pragma once

#include <loom/Error.h>
#include <loom/MeshData.h>

#include <string>

namespace loom {

struct GltfImportOptions {
    // Add a texture-coordinate attribute at location 2. Missing TEXCOORD_0
    // data falls back to (0, 0). Disabled by default so existing
    // position+normal shaders remain valid.
    bool import_texcoords = false;

    // Apply each node's world transform while merging primitives.
    bool apply_node_transforms = true;
};

// Imports a .glb or .gltf file into one indexed, interleaved MeshData with
// position (location 0) and normal (location 1) attributes, plus an optional
// texture-coordinate attribute (location 2) when `import_texcoords` is set.
// All mesh primitives reachable from the default scene are merged in node
// order. Skinning, animations, materials, and images are not imported.
Expected<MeshData, Error> importGLTF(
    const std::string& path, const GltfImportOptions& options = {});

}  // namespace loom
