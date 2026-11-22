#pragma once

#include <loom/MeshData.h>
#include <loom/import/ImportError.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace loom {

// File formats understood by the unified import facade. Format detection
// prefers content magic, using the (case-insensitive) file extension as a
// fallback or hint when content is inconclusive.
enum class ImportFormat : uint8_t {
    Unknown,
    Obj,
    Gltf,
    Glb,
    Png,
    Jpeg,
    Bmp,
    Tga,
    Ppm,
    Ktx,
};

ImportFormat detectImportFormat(std::string_view path);

struct MeshImportOptions {
    // Triangulate n-gon faces. When false, non-triangular OBJ faces are
    // rejected. glTF/GLB primitives are always triangles.
    bool triangulate = true;

    // Add a texture-coordinate attribute at location 2.
    bool import_texcoords = false;

    // Apply each glTF/GLB node's world transform while merging primitives.
    bool apply_node_transforms = true;
};

// Dispatches OBJ / glTF / GLB mesh import based on detectImportFormat().
// Materials, scenes, scene graphs, and skinned data remain available through
// their dedicated lower-level entry points.
Expected<MeshData, ImportError> importMesh(
    std::string_view path, const MeshImportOptions& options = {});

}  // namespace loom
