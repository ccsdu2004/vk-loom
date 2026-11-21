#pragma once

#include <loom/import/ImportError.h>
#include <loom/MeshData.h>

#include <string>

namespace loom {

struct ObjImportOptions {
    // Triangulate n-gon faces. When false, non-triangular faces are rejected.
    bool triangulate = true;

    // Add a texture-coordinate attribute at location 2. Missing `vt` data
    // falls back to (0, 0). Disabled by default so existing position+normal
    // shaders remain valid.
    bool import_texcoords = false;
};

// Imports an OBJ file into an indexed, interleaved MeshData with
// position (location 0) and normal (location 1) attributes, plus an optional
// texture-coordinate attribute (location 2) when `import_texcoords` is set.
// Vertices without normals receive a default +Z normal; callers can bake or
// compute normals afterwards. Materials are not imported.
Expected<MeshData, ImportError> importObj(
    const std::string& path, const ObjImportOptions& options = {});

}  // namespace loom
