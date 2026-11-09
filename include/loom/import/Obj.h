#pragma once

#include <loom/Error.h>
#include <loom/MeshData.h>

#include <string>

namespace loom {

struct ObjImportOptions {
    // Triangulate n-gon faces. When false, non-triangular faces are rejected.
    bool triangulate = true;
};

// Imports an OBJ file into an indexed, interleaved MeshData with
// position (location 0) and normal (location 1) attributes. Vertices without
// normals receive a default +Z normal; callers can bake or compute normals
// afterwards. UV channels and materials are not imported yet.
Expected<MeshData, Error> importObj(
    const std::string& path, const ObjImportOptions& options = {});

}  // namespace loom
