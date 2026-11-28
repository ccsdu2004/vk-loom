#pragma once

#include <loom_ext/Export.h>

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/MeshData.h>
#include <loom/ResourceDesc.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace loom {

// ---------------------------------------------------------------------------
// Errors
// ---------------------------------------------------------------------------

enum class ImportErrorCode : uint8_t {
    FileNotFound,
    ParseFailed,
    Unsupported,
    InvalidData,
};

struct LOOM_IMPORTER_API ImportError {
    ImportErrorCode code = ImportErrorCode::InvalidData;
    std::string     message;

    ImportError() = default;

    ImportError(ImportErrorCode code_value, std::string text)
        : code(code_value), message(std::move(text)) {}

    // Bridges helpers that still report through the core Error type.
    ImportError(const Error& error)
        : code(fromCoreCode(error.code)), message(error.message) {}

    Error toError() const {
        Error::Code core = Error::Code::MeshImportFailed;
        switch (code) {
            case ImportErrorCode::FileNotFound:
                core = Error::Code::MeshFileNotFound;
                break;
            case ImportErrorCode::ParseFailed:
            case ImportErrorCode::InvalidData:
                core = Error::Code::MeshImportFailed;
                break;
            case ImportErrorCode::Unsupported:
                core = Error::Code::NotImplemented;
                break;
        }
        return Error{core, message};
    }

    static ImportErrorCode fromCoreCode(Error::Code code) noexcept {
        switch (code) {
            case Error::Code::MeshFileNotFound:
            case Error::Code::TextureFileNotFound:
                return ImportErrorCode::FileNotFound;
            case Error::Code::NotImplemented:
                return ImportErrorCode::Unsupported;
            case Error::Code::MeshImportFailed:
            case Error::Code::TextureImportFailed:
                return ImportErrorCode::ParseFailed;
            default:
                return ImportErrorCode::InvalidData;
        }
    }
};

// ---------------------------------------------------------------------------
// Unified format detection / dispatch
// ---------------------------------------------------------------------------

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

LOOM_IMPORTER_API ImportFormat detectImportFormat(std::string_view path);

struct LOOM_IMPORTER_API MeshImportOptions {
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
LOOM_IMPORTER_API Expected<MeshData, ImportError> importMesh(
    std::string_view path, const MeshImportOptions& options = {});

// ---------------------------------------------------------------------------
// OBJ
// ---------------------------------------------------------------------------

struct LOOM_IMPORTER_API ObjImportOptions {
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
LOOM_IMPORTER_API Expected<MeshData, ImportError> importObj(
    const std::string& path, const ObjImportOptions& options = {});

// ---------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------

struct LOOM_IMPORTER_API TextureImage {
    TextureDesc            desc;
    std::vector<std::byte> pixels;  // RGBA8, tightly packed
};

// Loads an image file into RGBA8 pixels suitable for
// Renderer::createTexture(). The output format is RGBA8_SRGB. KTX files are
// detected and dispatched internally.
LOOM_IMPORTER_API Expected<TextureImage, ImportError> importTexture(const std::string& path);

// Lower-level KTX entry. Loads an uncompressed KTX1 texture into RGBA8
// base-level pixels. Array layers are supported; stored mip levels are ignored
// and regenerated by Renderer::createTexture(). Compressed and KTX2 files are
// rejected.
LOOM_IMPORTER_API Expected<TextureImage, ImportError> importKTX(const std::string& path);

// ---------------------------------------------------------------------------
// glTF data contracts
// ---------------------------------------------------------------------------

struct LOOM_IMPORTER_API GltfImportOptions {
    // Add a texture-coordinate attribute at location 2. Missing TEXCOORD_0
    // data falls back to (0, 0). Disabled by default so existing
    // position+normal shaders remain valid.
    bool import_texcoords = false;

    // Apply each node's world transform while merging primitives.
    bool apply_node_transforms = true;
};

enum class GltfAlphaMode : uint8_t {
    Opaque,
    Mask,
    Blend,
};

struct LOOM_IMPORTER_API GltfTextureInfo {
    int   texture = -1;  // Index into GltfSceneData::textures.
    int   texcoord = 0;
    float scale = 1.0f;  // normal texture scale / occlusion strength.
};

struct LOOM_IMPORTER_API GltfTexture {
    int image = -1;    // Index into GltfSceneData::images.
    int sampler = -1;  // Index into GltfSceneData::samplers.
};

// Decoded RGBA8 image data. The caller chooses the GPU texture format based
// on how the image is used (sRGB for color, UNORM for data).
struct LOOM_IMPORTER_API GltfImage {
    std::string            name;
    uint32_t               width = 0;
    uint32_t               height = 0;
    std::vector<std::byte> pixels;
};

struct LOOM_IMPORTER_API GltfMaterial {
    std::string name;
    glm::vec4   base_color_factor{1.0f};
    float       metallic_factor = 1.0f;
    float       roughness_factor = 1.0f;
    glm::vec3   emissive_factor{0.0f};

    GltfTextureInfo base_color_texture;
    GltfTextureInfo metallic_roughness_texture;
    GltfTextureInfo normal_texture;
    GltfTextureInfo occlusion_texture;
    GltfTextureInfo emissive_texture;

    // KHR_materials_pbrSpecularGlossiness fallback, used when no
    // metallic-roughness base color texture is present.
    glm::vec4       diffuse_factor{1.0f};
    glm::vec3       specular_factor{1.0f};
    float           glossiness_factor = 1.0f;
    GltfTextureInfo diffuse_texture;
    GltfTextureInfo specular_glossiness_texture;

    bool          double_sided = false;
    GltfAlphaMode alpha_mode = GltfAlphaMode::Opaque;
    float         alpha_cutoff = 0.5f;
};

struct LOOM_IMPORTER_API GltfPrimitive {
    uint32_t first_index = 0;
    uint32_t index_count = 0;
    int      material = -1;  // Index into GltfSceneData::materials.
};

// Material-aware import. The mesh layout is fixed:
// position(0, FLOAT3), normal(1, FLOAT3), texcoord(2, FLOAT2),
// tangent(3, FLOAT4). Missing normals/tangents use defaults.
struct LOOM_IMPORTER_API GltfSceneData {
    MeshData                       mesh;
    std::vector<GltfPrimitive>     primitives;
    std::vector<GltfMaterial>      materials;
    std::vector<GltfTexture>       textures;
    std::vector<SamplerDesc>       samplers;
    std::vector<GltfImage>         images;
};

struct LOOM_IMPORTER_API GltfNode {
    std::string            name;
    int                    parent = -1;
    int                    mesh = -1;  // Index into GltfSceneGraphData::meshes.
    glm::mat4              local_transform{1.0f};
    std::vector<int>       children;
};

struct LOOM_IMPORTER_API GltfNodeMesh {
    MeshData                  mesh;  // Local space; apply node transforms.
    std::vector<GltfPrimitive> primitives;
};

struct LOOM_IMPORTER_API GltfSceneGraphData {
    std::vector<GltfNodeMesh>  meshes;
    std::vector<GltfNode>      nodes;
    std::vector<int>           roots;
    std::vector<GltfMaterial>  materials;
    std::vector<GltfTexture>   textures;
    std::vector<SamplerDesc>   samplers;
    std::vector<GltfImage>     images;
};

// Imports a .glb or .gltf file into one indexed, interleaved MeshData with
// position (location 0) and normal (location 1) attributes, plus an optional
// texture-coordinate attribute (location 2) when `import_texcoords` is set.
// All mesh primitives reachable from the default scene are merged in node
// order. Skinning, animations, materials, and images are not imported.
LOOM_IMPORTER_API Expected<MeshData, ImportError> importGLTF(
    const std::string& path, const GltfImportOptions& options = {});

// Canonical-style alias for importGLTF().
inline Expected<MeshData, ImportError> importGltf(
    const std::string& path, const GltfImportOptions& options = {}) {
    return importGLTF(path, options);
}

// Material-aware scene import. Geometry is merged into GltfSceneData::mesh in
// node order, with primitive ranges indexing into materials.
LOOM_IMPORTER_API Expected<GltfSceneData, ImportError> importGltfScene(const std::string& path);

// Preserves the glTF node hierarchy; node meshes remain in local space and
// reference primitives by index.
LOOM_IMPORTER_API Expected<GltfSceneGraphData, ImportError> importGltfSceneGraph(
    const std::string& path);

// ---------------------------------------------------------------------------
// Skinned glTF
// ---------------------------------------------------------------------------

struct LOOM_IMPORTER_API SkinnedGltfNode {
    int          parent = -1;
    glm::vec3    translation{0.0f};
    glm::quat    rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3    scale{1.0f};
    bool         has_matrix = false;
    glm::mat4    matrix{1.0f};
};

enum class SkinnedGltfPath : uint8_t {
    Translation,
    Rotation,
    Scale,
};

struct LOOM_IMPORTER_API SkinnedGltfSampler {
    int                    node = -1;
    SkinnedGltfPath        path = SkinnedGltfPath::Translation;
    bool                   step = false;
    std::vector<float>     times;
    std::vector<glm::vec4> values;
};

struct LOOM_IMPORTER_API SkinnedGltfAnimation {
    std::string                     name;
    float                           duration = 0.0f;
    std::vector<SkinnedGltfSampler> samplers;
};

// First skinned primitive from the default scene. Vertex layout is fixed:
// position(0), normal(1), texcoord(2), joints(3, UINT8_4),
// weights(4, FLOAT4).
struct LOOM_IMPORTER_API SkinnedGltfData {
    MeshData                             mesh;
    std::vector<SkinnedGltfNode>         nodes;
    std::vector<int>                     joints;
    std::vector<glm::mat4>               inverse_bind_matrices;
    std::vector<SkinnedGltfAnimation>    animations;
    glm::vec4                            base_color_factor{1.0f};
    TextureImage                         base_color_texture;
    bool                                 has_base_color_texture = false;
};

LOOM_IMPORTER_API Expected<SkinnedGltfData, ImportError> importSkinnedGLTF(
    const std::string& path);

// Canonical-style alias. Lower-level entry point preserved above.
inline Expected<SkinnedGltfData, ImportError> importSkinnedGltf(
    const std::string& path) {
    return importSkinnedGLTF(path);
}

}  // namespace loom
