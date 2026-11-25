#pragma once

#include <loom/Error.h>
#include <loom/import/Import.h>

#include <cstdint>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

namespace tinygltf {
class Model;
}

namespace loom::detail::gltf {

struct MeshBuildData {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    std::vector<glm::vec4> tangents;
    std::vector<uint32_t> indices;
    std::vector<GltfPrimitive> primitives;
};

Expected<MeshBuildData, Error> buildMeshData(
    const tinygltf::Model& model, int mesh_index, const glm::mat4& world,
    bool import_texcoords, bool import_tangents,
    std::string_view context);

}  // namespace loom::detail::gltf
