#pragma once

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/MeshData.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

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

enum class GltfAlphaMode : uint8_t {
    Opaque,
    Mask,
    Blend,
};

struct GltfTextureInfo {
    int   texture = -1;  // Index into GltfSceneData::textures.
    int   texcoord = 0;
    float scale = 1.0f;  // normal texture scale / occlusion strength.
};

struct GltfTexture {
    int image = -1;    // Index into GltfSceneData::images.
    int sampler = -1;  // Index into GltfSceneData::samplers.
};

// Decoded RGBA8 image data. The caller chooses the GPU texture format based
// on how the image is used (sRGB for color, UNORM for data).
struct GltfImage {
    std::string            name;
    uint32_t               width = 0;
    uint32_t               height = 0;
    std::vector<std::byte> pixels;
};

struct GltfMaterial {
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

struct GltfPrimitive {
    uint32_t first_index = 0;
    uint32_t index_count = 0;
    int      material = -1;  // Index into GltfSceneData::materials.
};

// Material-aware import. The mesh layout is fixed:
// position(0, FLOAT3), normal(1, FLOAT3), texcoord(2, FLOAT2),
// tangent(3, FLOAT4). Missing normals/tangents use defaults.
struct GltfSceneData {
    MeshData                       mesh;
    std::vector<GltfPrimitive>     primitives;
    std::vector<GltfMaterial>      materials;
    std::vector<GltfTexture>       textures;
    std::vector<SamplerDesc>       samplers;
    std::vector<GltfImage>         images;
};

Expected<GltfSceneData, Error> importGltfScene(const std::string& path);

struct GltfNode {
    std::string            name;
    int                    parent = -1;
    int                    mesh = -1;  // Index into GltfSceneGraphData::meshes.
    glm::mat4              local_transform{1.0f};
    std::vector<int>       children;
};

struct GltfNodeMesh {
    MeshData                  mesh;  // Local space; apply node transforms.
    std::vector<GltfPrimitive> primitives;
};

struct GltfSceneGraphData {
    std::vector<GltfNodeMesh>  meshes;
    std::vector<GltfNode>      nodes;
    std::vector<int>           roots;
    std::vector<GltfMaterial>  materials;
    std::vector<GltfTexture>   textures;
    std::vector<SamplerDesc>   samplers;
    std::vector<GltfImage>     images;
};

Expected<GltfSceneGraphData, Error> importGltfSceneGraph(
    const std::string& path);

}  // namespace loom
