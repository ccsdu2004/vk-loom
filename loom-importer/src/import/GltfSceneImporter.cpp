#include <loom/import/Import.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <tiny_gltf.h>

#include "GltfLoader.h"
#include "GltfMaterialDecoder.h"
#include "GltfMeshBuilder.h"

namespace loom {

Expected<GltfSceneData, ImportError> importGltfScene(const std::string& path) {
    auto loaded = detail::gltf::loadGltfModel(path, "importGltfScene");
    if (!loaded) {
        return loaded.error();
    }
    const tinygltf::Model& model = *loaded;

    GltfSceneData result;
    result.materials.reserve(model.materials.size());
    for (const tinygltf::Material& material : model.materials) {
        result.materials.push_back(detail::gltf::convertMaterial(material));
    }
    result.samplers.reserve(model.samplers.size());
    for (const tinygltf::Sampler& sampler : model.samplers) {
        result.samplers.push_back(detail::gltf::convertSampler(sampler));
    }
    result.textures.reserve(model.textures.size());
    for (const tinygltf::Texture& texture : model.textures) {
        result.textures.push_back(
            GltfTexture{texture.source, texture.sampler});
    }

    const std::filesystem::path base_dir =
        std::filesystem::path(path).parent_path();
    result.images.reserve(model.images.size());
    for (size_t i = 0; i < model.images.size(); ++i) {
        auto image = detail::gltf::decodeImage(model, i, base_dir.string());
        if (!image) {
            return image.error();
        }
        result.images.push_back(std::move(*image));
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    std::vector<glm::vec4> tangents;
    std::vector<uint32_t> indices;

    auto appendMesh = [&](int mesh_index,
                          const glm::mat4& world) -> Expected<void, Error> {
        auto built = detail::gltf::buildMeshData(
            model, mesh_index, world, true, true, "importGltfScene");
        if (!built) {
            return built.error();
        }
        const uint32_t base = static_cast<uint32_t>(positions.size());
        positions.insert(positions.end(), built->positions.begin(),
                         built->positions.end());
        normals.insert(normals.end(), built->normals.begin(),
                       built->normals.end());
        texcoords.insert(texcoords.end(), built->texcoords.begin(),
                         built->texcoords.end());
        tangents.insert(tangents.end(), built->tangents.begin(),
                        built->tangents.end());
        indices.reserve(indices.size() + built->indices.size());
        for (uint32_t index : built->indices) {
            indices.push_back(base + index);
        }
        for (GltfPrimitive primitive : built->primitives) {
            primitive.first_index += base;
            result.primitives.push_back(primitive);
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
                         "importGltfScene: node index is out of range"};
        }
        if (visiting[static_cast<size_t>(node_index)]) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: node hierarchy contains a cycle"};
        }
        visiting[static_cast<size_t>(node_index)] = true;

        const tinygltf::Node& node =
            model.nodes[static_cast<size_t>(node_index)];
        const glm::mat4 world =
            parent * detail::gltf::nodeTransform(node);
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
                     "importGltfScene: file contains no triangle geometry"};
    }

    result.mesh = mesh_data::fromPositionsNormalsTexcoordsTangents(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals),
        std::span<const glm::vec2>(texcoords),
        std::span<const glm::vec4>(tangents));
    if (result.mesh.layout.attributes.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: failed to build a valid vertex layout"};
    }
    result.mesh.indices = std::move(indices);
    if (auto valid = result.mesh.validate(); !valid) {
        return valid.error();
    }
    return result;
}


Expected<GltfSceneGraphData, ImportError> importGltfSceneGraph(
    const std::string& path) {
    auto scene_result = importGltfScene(path);
    if (!scene_result) {
        return scene_result.error();
    }

    auto loaded = detail::gltf::loadGltfModel(path, "importGltfSceneGraph");
    if (!loaded) {
        return loaded.error();
    }
    const tinygltf::Model& model = *loaded;

    GltfSceneGraphData result;
    result.materials = std::move(scene_result->materials);
    result.textures = std::move(scene_result->textures);
    result.samplers = std::move(scene_result->samplers);
    result.images = std::move(scene_result->images);

    const auto append_mesh = [&](int mesh_index)
        -> Expected<GltfNodeMesh, Error> {
        auto built = detail::gltf::buildMeshData(
            model, mesh_index, glm::mat4(1.0f), true, false,
            "importGltfSceneGraph");
        if (!built) {
            return built.error();
        }
        if (built->positions.empty() || built->indices.empty()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfSceneGraph: mesh has no geometry"};
        }
        GltfNodeMesh node_mesh;
        node_mesh.mesh = mesh_data::fromPositionsNormalsTexcoords(
            std::span<const glm::vec3>(built->positions),
            std::span<const glm::vec3>(built->normals),
            std::span<const glm::vec2>(built->texcoords));
        node_mesh.mesh.indices = std::move(built->indices);
        node_mesh.primitives = std::move(built->primitives);
        if (!node_mesh.mesh.validate()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfSceneGraph: invalid mesh data"};
        }
        return node_mesh;
    };

    result.meshes.reserve(model.meshes.size());
    for (size_t i = 0; i < model.meshes.size(); ++i) {
        auto mesh = append_mesh(static_cast<int>(i));
        if (!mesh) {
            return mesh.error();
        }
        result.meshes.push_back(std::move(*mesh));
    }

    result.nodes.resize(model.nodes.size());
    for (size_t i = 0; i < model.nodes.size(); ++i) {
        const tinygltf::Node& source = model.nodes[i];
        GltfNode& node = result.nodes[i];
        node.name = source.name;
        node.mesh = source.mesh;
        node.local_transform = detail::gltf::nodeTransform(source);
        node.children = source.children;
    }
    for (size_t i = 0; i < result.nodes.size(); ++i) {
        for (int child : result.nodes[i].children) {
            if (child >= 0 && static_cast<size_t>(child) < result.nodes.size()) {
                result.nodes[static_cast<size_t>(child)].parent =
                    static_cast<int>(i);
            }
        }
    }

    if (!model.scenes.empty()) {
        const int scene_index =
            (model.defaultScene >= 0 &&
             static_cast<size_t>(model.defaultScene) < model.scenes.size())
                ? model.defaultScene
                : 0;
        result.roots = model.scenes[static_cast<size_t>(scene_index)].nodes;
    }
    if (result.roots.empty()) {
        for (size_t i = 0; i < result.nodes.size(); ++i) {
            if (result.nodes[i].parent < 0) {
                result.roots.push_back(static_cast<int>(i));
            }
        }
    }

    return result;
}

}  // namespace loom
