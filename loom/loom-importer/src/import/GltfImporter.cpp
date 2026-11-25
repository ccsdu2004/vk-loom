#include <loom/import/Import.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <stb_image.h>
#include <tiny_gltf.h>

#include "GltfAccessor.h"
#include "GltfLoader.h"
#include "GltfMeshBuilder.h"

namespace loom {

Expected<MeshData, ImportError> importGLTF(const std::string& path,
                                     const GltfImportOptions& options) {
    auto loaded = detail::gltf::loadGltfModel(path, "importGLTF");
    if (!loaded) {
        return loaded.error();
    }
    const tinygltf::Model& model = *loaded;

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    std::vector<uint32_t> indices;

    auto appendMesh = [&](int mesh_index,
                          const glm::mat4& world) -> Expected<void, Error> {
        auto built = detail::gltf::buildMeshData(
            model, mesh_index, world, options.import_texcoords, false,
            "importGLTF");
        if (!built) {
            return built.error();
        }
        const uint32_t base = static_cast<uint32_t>(positions.size());
        positions.insert(positions.end(), built->positions.begin(),
                         built->positions.end());
        normals.insert(normals.end(), built->normals.begin(),
                       built->normals.end());
        if (options.import_texcoords) {
            texcoords.insert(texcoords.end(), built->texcoords.begin(),
                             built->texcoords.end());
        }
        indices.reserve(indices.size() + built->indices.size());
        for (uint32_t index : built->indices) {
            indices.push_back(base + index);
        }
        return {};
    };

    const std::vector<int> roots = detail::gltf::sceneRoots(model);

    std::vector<bool> visiting(model.nodes.size(), false);
    std::function<Expected<void, Error>(int, const glm::mat4&)> visit =
        [&](int node_index,
            const glm::mat4& parent) -> Expected<void, Error> {
        if (node_index < 0 ||
            static_cast<size_t>(node_index) >= model.nodes.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGLTF: node index is out of range"};
        }
        if (visiting[static_cast<size_t>(node_index)]) {
            return Error{Error::Code::MeshImportFailed,
                         "importGLTF: node hierarchy contains a cycle"};
        }
        visiting[static_cast<size_t>(node_index)] = true;

        const tinygltf::Node& node =
            model.nodes[static_cast<size_t>(node_index)];
        const glm::mat4 world =
            options.apply_node_transforms
                ? parent * detail::gltf::nodeTransform(node)
                : glm::mat4(1.0f);
        if (node.mesh >= 0) {
            auto appended = appendMesh(node.mesh, world);
            if (!appended) {
                return appended;
            }
        }
        for (int child : node.children) {
            auto visited = visit(child, world);
            if (!visited) {
                return visited;
            }
        }

        visiting[static_cast<size_t>(node_index)] = false;
        return {};
    };

    for (int root : roots) {
        auto visited = visit(root, glm::mat4(1.0f));
        if (!visited) {
            return visited.error();
        }
    }

    if (positions.empty() || indices.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: file contains no triangle geometry"};
    }

    MeshData mesh;
    if (options.import_texcoords) {
        mesh = mesh_data::fromPositionsNormalsTexcoords(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec3>(normals),
            std::span<const glm::vec2>(texcoords));
    } else {
        mesh = mesh_data::fromPositionsNormals(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec3>(normals));
    }
    if (mesh.layout.attributes.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: failed to build a valid vertex layout"};
    }
    mesh.indices = std::move(indices);
    if (auto valid = mesh.validate(); !valid) {
        return valid.error();
    }
    return mesh;
}

}  // namespace loom
