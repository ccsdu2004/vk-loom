#pragma once

#include <loom/import/ImportError.h>
#include <loom/MeshData.h>
#include <loom/import/Image.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <vector>

namespace loom {

struct SkinnedGltfNode {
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

struct SkinnedGltfSampler {
    int                    node = -1;
    SkinnedGltfPath        path = SkinnedGltfPath::Translation;
    bool                   step = false;
    std::vector<float>     times;
    std::vector<glm::vec4> values;
};

struct SkinnedGltfAnimation {
    std::string                     name;
    float                           duration = 0.0f;
    std::vector<SkinnedGltfSampler> samplers;
};

// First skinned primitive from the default scene. Vertex layout is fixed:
// position(0), normal(1), texcoord(2), joints(3, UINT8_4),
// weights(4, FLOAT4).
struct SkinnedGltfData {
    MeshData                             mesh;
    std::vector<SkinnedGltfNode>         nodes;
    std::vector<int>                     joints;
    std::vector<glm::mat4>               inverse_bind_matrices;
    std::vector<SkinnedGltfAnimation>    animations;
    glm::vec4                            base_color_factor{1.0f};
    TextureImage                         base_color_texture;
    bool                                 has_base_color_texture = false;
};

Expected<SkinnedGltfData, ImportError> importSkinnedGLTF(const std::string& path);

// Canonical-style alias. Lower-level entry point preserved above.
inline Expected<SkinnedGltfData, ImportError> importSkinnedGltf(
    const std::string& path) {
    return importSkinnedGLTF(path);
}

}  // namespace loom
