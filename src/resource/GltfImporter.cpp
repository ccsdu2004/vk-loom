#include <loom/import/Gltf.h>
#include <loom/import/SkinnedGltf.h>

#include <stb_image.h>
#include <tiny_gltf.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace loom {
namespace {

struct AccessorView {
    const std::byte* data = nullptr;
    size_t           stride = 0;
    size_t           count = 0;
    int              component_type = 0;
    int              type = 0;
    bool             normalized = false;
    size_t           component_count = 0;
    size_t           component_size = 0;
    size_t           element_size = 0;
};

Expected<AccessorView, Error> makeAccessorView(const tinygltf::Model& model,
                                               int accessor_index) {
    if (accessor_index < 0 ||
        static_cast<size_t>(accessor_index) >= model.accessors.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor index is out of range"};
    }
    const tinygltf::Accessor& accessor =
        model.accessors[static_cast<size_t>(accessor_index)];
    if (accessor.sparse.isSparse) {
        return Error{Error::Code::NotImplemented,
                     "importGLTF: sparse accessors are not supported"};
    }
    if (accessor.bufferView < 0 ||
        static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor has no valid buffer view"};
    }
    const tinygltf::BufferView& view =
        model.bufferViews[static_cast<size_t>(accessor.bufferView)];
    if (view.buffer < 0 ||
        static_cast<size_t>(view.buffer) >= model.buffers.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: buffer view has no valid buffer"};
    }

    AccessorView result;
    result.count = accessor.count;
    result.component_type = accessor.componentType;
    result.type = accessor.type;
    result.normalized = accessor.normalized;
    result.component_size = static_cast<size_t>(
        tinygltf::GetComponentSizeInBytes(
            static_cast<uint32_t>(accessor.componentType)));
    result.component_count = static_cast<size_t>(
        tinygltf::GetNumComponentsInType(static_cast<uint32_t>(accessor.type)));
    if (result.component_size == 0 || result.component_count == 0) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor has an unsupported format"};
    }
    result.element_size = result.component_size * result.component_count;
    result.stride = view.byteStride == 0 ? result.element_size
                                         : view.byteStride;
    if (result.stride < result.element_size) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: buffer view stride is too small"};
    }

    const tinygltf::Buffer& buffer =
        model.buffers[static_cast<size_t>(view.buffer)];
    const size_t offset = view.byteOffset + accessor.byteOffset;
    if (offset > buffer.data.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor offset is outside the buffer"};
    }
    if (result.count > 0) {
        const size_t last = offset + (result.count - 1) * result.stride +
                            result.element_size;
        if (last > buffer.data.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGLTF: accessor data is truncated"};
        }
    }
    result.data = reinterpret_cast<const std::byte*>(buffer.data.data()) +
                  offset;
    return result;
}

float readComponent(const AccessorView& view, const std::byte* element,
                    size_t component) {
    const std::byte* source = element + component * view.component_size;
    switch (view.component_type) {
        case TINYGLTF_COMPONENT_TYPE_FLOAT: {
            float value = 0.0f;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
            uint8_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return view.normalized ? static_cast<float>(value) / 255.0f
                                   : static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return view.normalized ? static_cast<float>(value) / 65535.0f
                                   : static_cast<float>(value);
        }
        default:
            return 0.0f;
    }
}

uint32_t readIndex(const AccessorView& view, size_t index) {
    const std::byte* source = view.data + index * view.stride;
    switch (view.component_type) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
            uint8_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
            uint32_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        default:
            return 0;
    }
}

bool skipImageData(tinygltf::Image* image, int, std::string*, std::string*,
                   int, int, const unsigned char*, int, void*) {
    if (image != nullptr) {
        image->width = 1;
        image->height = 1;
        image->component = 4;
        image->bits = 8;
        image->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
        image->image = {0, 0, 0, 255};
    }
    return true;
}

glm::mat4 nodeTransform(const tinygltf::Node& node) {
    if (node.matrix.size() == 16) {
        return glm::make_mat4(node.matrix.data());
    }

    glm::vec3 translation(0.0f);
    if (node.translation.size() == 3) {
        translation = glm::vec3(static_cast<float>(node.translation[0]),
                                static_cast<float>(node.translation[1]),
                                static_cast<float>(node.translation[2]));
    }
    glm::quat rotation(1.0f, 0.0f, 0.0f, 0.0f);
    if (node.rotation.size() == 4) {
        rotation = glm::quat(
            static_cast<float>(node.rotation[3]),
            static_cast<float>(node.rotation[0]),
            static_cast<float>(node.rotation[1]),
            static_cast<float>(node.rotation[2]));
    }
    glm::vec3 scale(1.0f);
    if (node.scale.size() == 3) {
        scale = glm::vec3(static_cast<float>(node.scale[0]),
                          static_cast<float>(node.scale[1]),
                          static_cast<float>(node.scale[2]));
    }
    return glm::translate(glm::mat4(1.0f), translation) *
           glm::mat4_cast(rotation) * glm::scale(glm::mat4(1.0f), scale);
}

}  // namespace

Expected<MeshData, Error> importGLTF(const std::string& path,
                                     const GltfImportOptions& options) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::MeshFileNotFound,
                     "importGLTF: cannot open '" + path + "'"};
    }
    file.close();

    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(skipImageData, nullptr);
    tinygltf::Model model;
    std::string error;
    std::string warning;

    const size_t dot = path.find_last_of('.');
    std::string extension;
    if (dot != std::string::npos) {
        extension = path.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
    }

    bool loaded = false;
    if (extension == ".glb") {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path);
    } else if (extension == ".gltf") {
        loaded = loader.LoadASCIIFromFile(&model, &error, &warning, path);
    } else {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path) ||
                 loader.LoadASCIIFromFile(&model, &error, &warning, path);
    }
    if (!loaded) {
        std::string message = "importGLTF: failed to load '" + path + "'";
        if (!error.empty()) {
            message += ": " + error;
        }
        return Error{Error::Code::MeshImportFailed, std::move(message)};
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    std::vector<uint32_t> indices;

    auto appendMesh = [&](int mesh_index,
                          const glm::mat4& world) -> Expected<void, Error> {
        if (mesh_index < 0 ||
            static_cast<size_t>(mesh_index) >= model.meshes.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGLTF: mesh index is out of range"};
        }
        const tinygltf::Mesh& mesh =
            model.meshes[static_cast<size_t>(mesh_index)];
        for (const tinygltf::Primitive& primitive : mesh.primitives) {
            const int mode = primitive.mode == -1 ? TINYGLTF_MODE_TRIANGLES
                                                  : primitive.mode;
            if (mode != TINYGLTF_MODE_TRIANGLES) {
                return Error{Error::Code::NotImplemented,
                             "importGLTF: only triangle primitives are "
                             "supported"};
            }

            const auto position_it = primitive.attributes.find("POSITION");
            if (position_it == primitive.attributes.end()) {
                return Error{Error::Code::MeshImportFailed,
                             "importGLTF: primitive has no POSITION"};
            }
            auto position_accessor =
                makeAccessorView(model, position_it->second);
            if (!position_accessor) {
                return position_accessor.error();
            }
            const AccessorView& position_view = *position_accessor;
            if (position_view.component_type !=
                    TINYGLTF_COMPONENT_TYPE_FLOAT ||
                position_view.component_count != 3) {
                return Error{Error::Code::MeshImportFailed,
                             "importGLTF: POSITION must be a float VEC3"};
            }

            const auto normal_it = primitive.attributes.find("NORMAL");
            AccessorView normal_view;
            bool has_normals = normal_it != primitive.attributes.end();
            if (has_normals) {
                auto accessor = makeAccessorView(model, normal_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                normal_view = *accessor;
                if (normal_view.component_type !=
                        TINYGLTF_COMPONENT_TYPE_FLOAT ||
                    normal_view.component_count != 3 ||
                    normal_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGLTF: NORMAL must be a float VEC3 "
                                 "with the same count as POSITION"};
                }
            }

            const auto texcoord_it = primitive.attributes.find("TEXCOORD_0");
            AccessorView texcoord_view;
            bool has_texcoords =
                options.import_texcoords &&
                texcoord_it != primitive.attributes.end();
            if (has_texcoords) {
                auto accessor = makeAccessorView(model, texcoord_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                texcoord_view = *accessor;
                if (texcoord_view.component_count != 2 ||
                    texcoord_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGLTF: TEXCOORD_0 must be VEC2 with the "
                                 "same count as POSITION"};
                }
            }

            const uint32_t base =
                static_cast<uint32_t>(positions.size());
            const glm::mat3 normal_matrix =
                glm::transpose(glm::inverse(glm::mat3(world)));

            for (size_t i = 0; i < position_view.count; ++i) {
                const std::byte* element =
                    position_view.data + i * position_view.stride;
                const glm::vec4 local(readComponent(position_view, element, 0),
                                      readComponent(position_view, element, 1),
                                      readComponent(position_view, element, 2),
                                      1.0f);
                positions.push_back(glm::vec3(world * local));

                if (has_normals) {
                    const std::byte* normal_element =
                        normal_view.data + i * normal_view.stride;
                    const glm::vec3 normal(
                        readComponent(normal_view, normal_element, 0),
                        readComponent(normal_view, normal_element, 1),
                        readComponent(normal_view, normal_element, 2));
                    glm::vec3 transformed = normal_matrix * normal;
                    const float length = glm::length(transformed);
                    normals.push_back(length > 0.0f
                                          ? transformed / length
                                          : glm::vec3(0.0f, 0.0f, 1.0f));
                } else {
                    normals.push_back(glm::vec3(0.0f, 0.0f, 1.0f));
                }

                if (options.import_texcoords) {
                    if (has_texcoords) {
                        const std::byte* uv_element =
                            texcoord_view.data + i * texcoord_view.stride;
                        texcoords.emplace_back(
                            readComponent(texcoord_view, uv_element, 0),
                            readComponent(texcoord_view, uv_element, 1));
                    } else {
                        texcoords.emplace_back(0.0f, 0.0f);
                    }
                }
            }

            if (primitive.indices >= 0) {
                auto index_accessor =
                    makeAccessorView(model, primitive.indices);
                if (!index_accessor) {
                    return index_accessor.error();
                }
                const AccessorView& index_view = *index_accessor;
                if (index_view.component_count != 1 ||
                    (index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
                     index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT &&
                     index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGLTF: indices must be unsigned "
                                 "scalars"};
                }
                for (size_t i = 0; i < index_view.count; ++i) {
                    const uint32_t index = readIndex(index_view, i);
                    if (index >= position_view.count) {
                        return Error{
                            Error::Code::MeshImportFailed,
                            "importGLTF: index is outside the vertex range"};
                    }
                    indices.push_back(base + index);
                }
            } else {
                for (size_t i = 0; i < position_view.count; ++i) {
                    indices.push_back(base + static_cast<uint32_t>(i));
                }
            }
        }
        return {};
    };

    std::vector<int> roots;
    if (!model.scenes.empty()) {
        const int scene_index =
            (model.defaultScene >= 0 &&
             static_cast<size_t>(model.defaultScene) < model.scenes.size())
                ? model.defaultScene
                : 0;
        roots = model.scenes[static_cast<size_t>(scene_index)].nodes;
    }
    if (roots.empty()) {
        for (size_t i = 0; i < model.nodes.size(); ++i) {
            if (model.nodes[i].mesh >= 0) {
                roots.push_back(static_cast<int>(i));
            }
        }
    }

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
            options.apply_node_transforms ? parent * nodeTransform(node)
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


Expected<SkinnedGltfData, Error> importSkinnedGLTF(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::MeshFileNotFound,
                     "importSkinnedGLTF: cannot open '" + path + "'"};
    }
    file.close();

    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(skipImageData, nullptr);
    tinygltf::Model model;
    std::string error;
    std::string warning;

    const size_t dot = path.find_last_of('.');
    std::string extension;
    if (dot != std::string::npos) {
        extension = path.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
    }
    bool loaded = false;
    if (extension == ".glb") {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path);
    } else if (extension == ".gltf") {
        loaded = loader.LoadASCIIFromFile(&model, &error, &warning, path);
    } else {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path) ||
                 loader.LoadASCIIFromFile(&model, &error, &warning, path);
    }
    if (!loaded) {
        std::string message =
            "importSkinnedGLTF: failed to load '" + path + "'";
        if (!error.empty()) {
            message += ": " + error;
        }
        return Error{Error::Code::MeshImportFailed, std::move(message)};
    }

    int skinned_node = -1;
    for (size_t index = 0; index < model.nodes.size(); ++index) {
        if (model.nodes[index].mesh >= 0 && model.nodes[index].skin >= 0) {
            skinned_node = static_cast<int>(index);
            break;
        }
    }
    if (skinned_node < 0) {
        return Error{Error::Code::MeshImportFailed,
                     "importSkinnedGLTF: no skinned mesh node"};
    }

    SkinnedGltfData result;
    result.nodes.resize(model.nodes.size());
    for (size_t index = 0; index < model.nodes.size(); ++index) {
        const tinygltf::Node& source = model.nodes[index];
        SkinnedGltfNode& node = result.nodes[index];
        if (source.matrix.size() == 16) {
            node.has_matrix = true;
            node.matrix = glm::make_mat4(source.matrix.data());
        } else {
            if (source.translation.size() == 3) {
                node.translation = glm::vec3(
                    static_cast<float>(source.translation[0]),
                    static_cast<float>(source.translation[1]),
                    static_cast<float>(source.translation[2]));
            }
            if (source.rotation.size() == 4) {
                node.rotation = glm::quat(
                    static_cast<float>(source.rotation[3]),
                    static_cast<float>(source.rotation[0]),
                    static_cast<float>(source.rotation[1]),
                    static_cast<float>(source.rotation[2]));
            }
            if (source.scale.size() == 3) {
                node.scale = glm::vec3(
                    static_cast<float>(source.scale[0]),
                    static_cast<float>(source.scale[1]),
                    static_cast<float>(source.scale[2]));
            }
        }
    }

    std::vector<int> roots;
    if (!model.scenes.empty()) {
        const int scene_index =
            (model.defaultScene >= 0 &&
             static_cast<size_t>(model.defaultScene) < model.scenes.size())
                ? model.defaultScene
                : 0;
        roots = model.scenes[static_cast<size_t>(scene_index)].nodes;
    }
    if (roots.empty()) {
        for (size_t index = 0; index < model.nodes.size(); ++index) {
            if (model.nodes[index].mesh >= 0) {
                roots.push_back(static_cast<int>(index));
            }
        }
    }
    std::vector<bool> visiting(model.nodes.size(), false);
    std::function<Expected<void, Error>(int, int)> visit =
        [&](int index, int parent) -> Expected<void, Error> {
        if (index < 0 || static_cast<size_t>(index) >= model.nodes.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: node index is out of range"};
        }
        if (visiting[static_cast<size_t>(index)]) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: node hierarchy contains a cycle"};
        }
        visiting[static_cast<size_t>(index)] = true;
        result.nodes[static_cast<size_t>(index)].parent = parent;
        for (int child : model.nodes[static_cast<size_t>(index)].children) {
            auto visited = visit(child, index);
            if (!visited) {
                return visited;
            }
        }
        visiting[static_cast<size_t>(index)] = false;
        return {};
    };
    for (int root : roots) {
        auto visited = visit(root, -1);
        if (!visited) {
            return visited.error();
        }
    }

    const tinygltf::Node& source_node =
        model.nodes[static_cast<size_t>(skinned_node)];
    if (source_node.mesh < 0 ||
        static_cast<size_t>(source_node.mesh) >= model.meshes.size() ||
        source_node.skin < 0 ||
        static_cast<size_t>(source_node.skin) >= model.skins.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importSkinnedGLTF: invalid mesh or skin index"};
    }
    const tinygltf::Mesh& source_mesh =
        model.meshes[static_cast<size_t>(source_node.mesh)];
    if (source_mesh.primitives.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importSkinnedGLTF: mesh has no primitives"};
    }
    const tinygltf::Primitive& primitive = source_mesh.primitives.front();
    const int mode =
        primitive.mode == -1 ? TINYGLTF_MODE_TRIANGLES : primitive.mode;
    if (mode != TINYGLTF_MODE_TRIANGLES) {
        return Error{Error::Code::NotImplemented,
                     "importSkinnedGLTF: only triangle primitives are "
                     "supported"};
    }

    const auto position_it = primitive.attributes.find("POSITION");
    const auto joint_it = primitive.attributes.find("JOINTS_0");
    const auto weight_it = primitive.attributes.find("WEIGHTS_0");
    if (position_it == primitive.attributes.end() ||
        joint_it == primitive.attributes.end() ||
        weight_it == primitive.attributes.end()) {
        return Error{Error::Code::MeshImportFailed,
                     "importSkinnedGLTF: primitive must have POSITION, "
                     "JOINTS_0 and WEIGHTS_0"};
    }

    auto position_accessor = makeAccessorView(model, position_it->second);
    auto joint_accessor = makeAccessorView(model, joint_it->second);
    auto weight_accessor = makeAccessorView(model, weight_it->second);
    if (!position_accessor) return position_accessor.error();
    if (!joint_accessor) return joint_accessor.error();
    if (!weight_accessor) return weight_accessor.error();
    if (position_accessor->component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
        position_accessor->component_count != 3) {
        return Error{Error::Code::MeshImportFailed,
                     "importSkinnedGLTF: POSITION must be float VEC3"};
    }
    if (joint_accessor->component_count != 4 ||
        weight_accessor->component_count != 4) {
        return Error{Error::Code::MeshImportFailed,
                     "importSkinnedGLTF: JOINTS_0 / WEIGHTS_0 must be VEC4"};
    }

    AccessorView normal_view;
    const auto normal_it = primitive.attributes.find("NORMAL");
    if (normal_it != primitive.attributes.end()) {
        auto accessor = makeAccessorView(model, normal_it->second);
        if (!accessor) return accessor.error();
        normal_view = *accessor;
        if (normal_view.component_count != 3 ||
            normal_view.count != position_accessor->count) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: NORMAL must be VEC3"};
        }
    }
    AccessorView uv_view;
    const auto uv_it = primitive.attributes.find("TEXCOORD_0");
    if (uv_it != primitive.attributes.end()) {
        auto accessor = makeAccessorView(model, uv_it->second);
        if (!accessor) return accessor.error();
        uv_view = *accessor;
        if (uv_view.component_count != 2 ||
            uv_view.count != position_accessor->count) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: TEXCOORD_0 must be VEC2"};
        }
    }

    const size_t vertex_count = position_accessor->count;
    std::vector<glm::vec3> positions;
    positions.reserve(vertex_count);
    std::vector<std::byte> vertices(vertex_count * 52);
    for (size_t i = 0; i < vertex_count; ++i) {
        const std::byte* position_element =
            position_accessor->data + i * position_accessor->stride;
        glm::vec3 position(
            readComponent(*position_accessor, position_element, 0),
            readComponent(*position_accessor, position_element, 1),
            readComponent(*position_accessor, position_element, 2));
        positions.push_back(position);
        std::memcpy(vertices.data() + i * 52 + 0, &position.x, 4);
        std::memcpy(vertices.data() + i * 52 + 4, &position.y, 4);
        std::memcpy(vertices.data() + i * 52 + 8, &position.z, 4);

        glm::vec3 normal(0.0f, 0.0f, 1.0f);
        if (normal_it != primitive.attributes.end()) {
            const std::byte* element =
                normal_view.data + i * normal_view.stride;
            normal = glm::vec3(readComponent(normal_view, element, 0),
                               readComponent(normal_view, element, 1),
                               readComponent(normal_view, element, 2));
        }
        std::memcpy(vertices.data() + i * 52 + 12, &normal.x, 4);
        std::memcpy(vertices.data() + i * 52 + 16, &normal.y, 4);
        std::memcpy(vertices.data() + i * 52 + 20, &normal.z, 4);

        glm::vec2 uv(0.0f);
        if (uv_it != primitive.attributes.end()) {
            const std::byte* element = uv_view.data + i * uv_view.stride;
            uv = glm::vec2(readComponent(uv_view, element, 0),
                           readComponent(uv_view, element, 1));
        }
        std::memcpy(vertices.data() + i * 52 + 24, &uv.x, 4);
        std::memcpy(vertices.data() + i * 52 + 28, &uv.y, 4);

        const std::byte* joint_element =
            joint_accessor->data + i * joint_accessor->stride;
        const std::byte* weight_element =
            weight_accessor->data + i * weight_accessor->stride;
        for (int component = 0; component < 4; ++component) {
            const uint8_t joint = static_cast<uint8_t>(
                readComponent(*joint_accessor, joint_element, component));
            vertices[i * 52 + 32 + component] =
                static_cast<std::byte>(joint);
        }
        glm::vec4 weights(
            readComponent(*weight_accessor, weight_element, 0),
            readComponent(*weight_accessor, weight_element, 1),
            readComponent(*weight_accessor, weight_element, 2),
            readComponent(*weight_accessor, weight_element, 3));
        const float sum = weights.x + weights.y + weights.z + weights.w;
        if (sum > 0.0f) {
            weights /= sum;
        }
        std::memcpy(vertices.data() + i * 52 + 36, &weights.x, 4);
        std::memcpy(vertices.data() + i * 52 + 40, &weights.y, 4);
        std::memcpy(vertices.data() + i * 52 + 44, &weights.z, 4);
        std::memcpy(vertices.data() + i * 52 + 48, &weights.w, 4);
    }

    std::vector<uint32_t> indices;
    if (primitive.indices >= 0) {
        auto index_accessor = makeAccessorView(model, primitive.indices);
        if (!index_accessor) return index_accessor.error();
        if (index_accessor->component_count != 1 ||
            (index_accessor->component_type !=
                 TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
             index_accessor->component_type !=
                 TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT &&
             index_accessor->component_type !=
                 TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: indices must be unsigned "
                         "scalars"};
        }
        indices.reserve(index_accessor->count);
        for (size_t i = 0; i < index_accessor->count; ++i) {
            const std::byte* element =
                index_accessor->data + i * index_accessor->stride;
            uint32_t index = 0;
            if (index_accessor->component_type ==
                TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) {
                uint8_t value = 0;
                std::memcpy(&value, element, 1);
                index = value;
            } else if (index_accessor->component_type ==
                       TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
                uint16_t value = 0;
                std::memcpy(&value, element, 2);
                index = value;
            } else {
                std::memcpy(&index, element, 4);
            }
            if (index >= vertex_count) {
                return Error{Error::Code::MeshImportFailed,
                             "importSkinnedGLTF: index out of range"};
            }
            indices.push_back(index);
        }
    } else {
        indices.resize(vertex_count);
        for (size_t i = 0; i < vertex_count; ++i) {
            indices[i] = static_cast<uint32_t>(i);
        }
    }

    result.mesh.layout = VertexLayout{
        .stride = 52,
        .attributes = {
            {0, VertexFormat::FLOAT3, 0},
            {1, VertexFormat::FLOAT3, 12},
            {2, VertexFormat::FLOAT2, 24},
            {3, VertexFormat::UINT8_4, 32},
            {4, VertexFormat::FLOAT4, 36},
        },
    };
    result.mesh.vertex_data = std::move(vertices);
    result.mesh.indices = std::move(indices);
    result.mesh.local_bounds = BoundingBox::fromPositions(positions);
    if (auto valid = result.mesh.validate(); !valid) {
        return valid.error();
    }

    const tinygltf::Skin& skin =
        model.skins[static_cast<size_t>(source_node.skin)];
    result.joints = skin.joints;
    result.inverse_bind_matrices.assign(skin.joints.size(), glm::mat4(1.0f));
    if (skin.inverseBindMatrices >= 0) {
        auto accessor = makeAccessorView(model, skin.inverseBindMatrices);
        if (!accessor) return accessor.error();
        if (accessor->component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
            accessor->component_count != 16 ||
            accessor->count < skin.joints.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: invalid inverse bind matrices"};
        }
        for (size_t joint = 0; joint < skin.joints.size(); ++joint) {
            const std::byte* element =
                accessor->data + joint * accessor->stride;
            glm::mat4 matrix(1.0f);
            for (int column = 0; column < 4; ++column) {
                for (int row = 0; row < 4; ++row) {
                    matrix[column][row] = readComponent(
                        *accessor, element, column * 4 + row);
                }
            }
            result.inverse_bind_matrices[joint] = matrix;
        }
    }

    if (primitive.material >= 0 &&
        static_cast<size_t>(primitive.material) < model.materials.size()) {
        const tinygltf::Material& material =
            model.materials[static_cast<size_t>(primitive.material)];
        int texture_index = -1;
        if (material.pbrMetallicRoughness.baseColorTexture.index >= 0) {
            texture_index =
                material.pbrMetallicRoughness.baseColorTexture.index;
            if (material.pbrMetallicRoughness.baseColorFactor.size() >= 4) {
                const auto& factor =
                    material.pbrMetallicRoughness.baseColorFactor;
                result.base_color_factor = glm::vec4(
                    static_cast<float>(factor[0]),
                    static_cast<float>(factor[1]),
                    static_cast<float>(factor[2]),
                    static_cast<float>(factor[3]));
            }
        } else {
            const auto extension = material.extensions.find(
                "KHR_materials_pbrSpecularGlossiness");
            if (extension != material.extensions.end() &&
                extension->second.IsObject()) {
                const tinygltf::Value& value = extension->second;
                const tinygltf::Value& texture =
                    value.Get("diffuseTexture");
                if (texture.IsObject() && texture.Has("index")) {
                    texture_index = texture.Get("index").Get<int>();
                }
                const tinygltf::Value& factor = value.Get("diffuseFactor");
                if (factor.IsArray() && factor.ArrayLen() >= 4) {
                    result.base_color_factor = glm::vec4(
                        static_cast<float>(factor.Get(0).Get<double>()),
                        static_cast<float>(factor.Get(1).Get<double>()),
                        static_cast<float>(factor.Get(2).Get<double>()),
                        static_cast<float>(factor.Get(3).Get<double>()));
                }
            }
        }
        if (texture_index >= 0 &&
            static_cast<size_t>(texture_index) < model.textures.size()) {
            const tinygltf::Texture& texture =
                model.textures[static_cast<size_t>(texture_index)];
            const int image_index = texture.source;
            if (image_index >= 0 &&
                static_cast<size_t>(image_index) < model.images.size()) {
                const tinygltf::Image& image =
                    model.images[static_cast<size_t>(image_index)];
                if (image.bufferView >= 0 &&
                    static_cast<size_t>(image.bufferView) <
                        model.bufferViews.size()) {
                    const tinygltf::BufferView& view =
                        model.bufferViews[static_cast<size_t>(image.bufferView)];
                    if (view.buffer >= 0 &&
                        static_cast<size_t>(view.buffer) <
                            model.buffers.size()) {
                        const tinygltf::Buffer& buffer =
                            model.buffers[static_cast<size_t>(view.buffer)];
                        if (view.byteOffset + view.byteLength <=
                            buffer.data.size()) {
                            int width = 0;
                            int height = 0;
                            int channels = 0;
                            unsigned char* pixels = stbi_load_from_memory(
                                buffer.data.data() + view.byteOffset,
                                static_cast<int>(view.byteLength), &width,
                                &height, &channels, 4);
                            if (pixels != nullptr && width > 0 &&
                                height > 0) {
                                result.base_color_texture.desc.format =
                                    TextureFormat::RGBA8_SRGB;
                                result.base_color_texture.desc.width =
                                    static_cast<uint32_t>(width);
                                result.base_color_texture.desc.height =
                                    static_cast<uint32_t>(height);
                                result.base_color_texture.desc.mip_levels = 1;
                                result.base_color_texture.desc.array_layers = 1;
                                const size_t byte_count =
                                    static_cast<size_t>(width) * height * 4u;
                                const auto* bytes =
                                    reinterpret_cast<const std::byte*>(pixels);
                                result.base_color_texture.pixels.assign(
                                    bytes, bytes + byte_count);
                                result.has_base_color_texture = true;
                                stbi_image_free(pixels);
                            }
                        }
                    }
                }
            }
        }
    }

    for (const tinygltf::Animation& animation : model.animations) {
        SkinnedGltfAnimation clip;
        clip.name = animation.name;
        for (const tinygltf::AnimationChannel& channel : animation.channels) {
            if (channel.target_node < 0 ||
                static_cast<size_t>(channel.target_node) >=
                    model.nodes.size() ||
                channel.sampler < 0 ||
                static_cast<size_t>(channel.sampler) >=
                    animation.samplers.size()) {
                continue;
            }
            const tinygltf::AnimationSampler& source_sampler =
                animation.samplers[static_cast<size_t>(channel.sampler)];
            SkinnedGltfSampler sampler;
            sampler.node = channel.target_node;
            if (channel.target_path == "translation") {
                sampler.path = SkinnedGltfPath::Translation;
            } else if (channel.target_path == "rotation") {
                sampler.path = SkinnedGltfPath::Rotation;
            } else if (channel.target_path == "scale") {
                sampler.path = SkinnedGltfPath::Scale;
            } else {
                continue;
            }
            if (source_sampler.interpolation == "CUBICSPLINE") {
                continue;
            }
            sampler.step = source_sampler.interpolation == "STEP";
            auto input = makeAccessorView(model, source_sampler.input);
            auto output = makeAccessorView(model, source_sampler.output);
            if (!input || !output) {
                continue;
            }
            if (input->component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
                input->component_count != 1) {
                continue;
            }
            const size_t components =
                sampler.path == SkinnedGltfPath::Rotation ? 4u : 3u;
            if (output->component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
                output->component_count != components ||
                output->count < input->count) {
                continue;
            }
            sampler.times.reserve(input->count);
            for (size_t i = 0; i < input->count; ++i) {
                const std::byte* element = input->data + i * input->stride;
                sampler.times.push_back(readComponent(*input, element, 0));
            }
            sampler.values.reserve(input->count);
            for (size_t i = 0; i < input->count; ++i) {
                const std::byte* element = output->data + i * output->stride;
                glm::vec4 value(0.0f);
                for (size_t component = 0; component < components;
                     ++component) {
                    value[component] =
                        readComponent(*output, element, component);
                }
                sampler.values.push_back(value);
            }
            if (!sampler.times.empty()) {
                clip.duration = std::max(clip.duration, sampler.times.back());
                clip.samplers.push_back(std::move(sampler));
            }
        }
        if (!clip.samplers.empty()) {
            result.animations.push_back(std::move(clip));
        }
    }

    return result;
}


namespace {

GltfTextureInfo textureInfoFrom(const tinygltf::TextureInfo& info) {
    GltfTextureInfo result;
    result.texture = info.index;
    result.texcoord = info.texCoord;
    return result;
}

GltfTextureInfo textureInfoFrom(const tinygltf::NormalTextureInfo& info) {
    GltfTextureInfo result;
    result.texture = info.index;
    result.texcoord = info.texCoord;
    result.scale = static_cast<float>(info.scale);
    return result;
}

GltfTextureInfo textureInfoFrom(const tinygltf::OcclusionTextureInfo& info) {
    GltfTextureInfo result;
    result.texture = info.index;
    result.texcoord = info.texCoord;
    result.scale = static_cast<float>(info.strength);
    return result;
}

glm::vec4 valueVec4(const tinygltf::Value& value, const glm::vec4& fallback) {
    if (!value.IsArray() || value.ArrayLen() < 4) {
        return fallback;
    }
    return glm::vec4(
        static_cast<float>(value.Get(0).Get<double>()),
        static_cast<float>(value.Get(1).Get<double>()),
        static_cast<float>(value.Get(2).Get<double>()),
        static_cast<float>(value.Get(3).Get<double>()));
}

glm::vec3 valueVec3(const tinygltf::Value& value, const glm::vec3& fallback) {
    if (!value.IsArray() || value.ArrayLen() < 3) {
        return fallback;
    }
    return glm::vec3(
        static_cast<float>(value.Get(0).Get<double>()),
        static_cast<float>(value.Get(1).Get<double>()),
        static_cast<float>(value.Get(2).Get<double>()));
}

GltfTextureInfo extensionTextureInfo(const tinygltf::Value& object,
                                     const char* name) {
    if (!object.IsObject() || !object.Has(name)) {
        return {};
    }
    const tinygltf::Value& value = object.Get(name);
    if (!value.IsObject() || !value.Has("index")) {
        return {};
    }
    GltfTextureInfo result;
    result.texture = value.Get("index").Get<int>();
    if (value.Has("texCoord")) {
        result.texcoord = value.Get("texCoord").Get<int>();
    }
    return result;
}

GltfMaterial convertMaterial(const tinygltf::Material& source) {
    GltfMaterial material;
    material.name = source.name;

    const tinygltf::PbrMetallicRoughness& pbr =
        source.pbrMetallicRoughness;
    if (pbr.baseColorFactor.size() >= 4) {
        material.base_color_factor = glm::vec4(
            static_cast<float>(pbr.baseColorFactor[0]),
            static_cast<float>(pbr.baseColorFactor[1]),
            static_cast<float>(pbr.baseColorFactor[2]),
            static_cast<float>(pbr.baseColorFactor[3]));
    }
    material.metallic_factor =
        static_cast<float>(pbr.metallicFactor);
    material.roughness_factor =
        static_cast<float>(pbr.roughnessFactor);
    material.base_color_texture = textureInfoFrom(pbr.baseColorTexture);
    material.metallic_roughness_texture =
        textureInfoFrom(pbr.metallicRoughnessTexture);

    if (source.emissiveFactor.size() >= 3) {
        material.emissive_factor = glm::vec3(
            static_cast<float>(source.emissiveFactor[0]),
            static_cast<float>(source.emissiveFactor[1]),
            static_cast<float>(source.emissiveFactor[2]));
    }
    material.normal_texture = textureInfoFrom(source.normalTexture);
    material.occlusion_texture = textureInfoFrom(source.occlusionTexture);
    material.emissive_texture = textureInfoFrom(source.emissiveTexture);

    material.double_sided = source.doubleSided;
    material.alpha_cutoff = static_cast<float>(source.alphaCutoff);
    if (source.alphaMode == "MASK") {
        material.alpha_mode = GltfAlphaMode::Mask;
    } else if (source.alphaMode == "BLEND") {
        material.alpha_mode = GltfAlphaMode::Blend;
    }

    const auto extension = source.extensions.find(
        "KHR_materials_pbrSpecularGlossiness");
    if (extension != source.extensions.end() &&
        extension->second.IsObject()) {
        const tinygltf::Value& value = extension->second;
        if (value.Has("diffuseFactor")) {
            material.diffuse_factor =
                valueVec4(value.Get("diffuseFactor"),
                          material.diffuse_factor);
        }
        if (value.Has("specularFactor")) {
            material.specular_factor =
                valueVec3(value.Get("specularFactor"),
                          material.specular_factor);
        }
        if (value.Has("glossinessFactor")) {
            material.glossiness_factor = static_cast<float>(
                value.Get("glossinessFactor").Get<double>());
        }
        material.diffuse_texture =
            extensionTextureInfo(value, "diffuseTexture");
        material.specular_glossiness_texture =
            extensionTextureInfo(value, "specularGlossinessTexture");
    }

    return material;
}

SamplerDesc convertSampler(const tinygltf::Sampler& source) {
    SamplerDesc sampler;
    sampler.mag_filter =
        source.magFilter == TINYGLTF_TEXTURE_FILTER_NEAREST
            ? FilterMode::Nearest
            : FilterMode::Linear;

    switch (source.minFilter) {
        case TINYGLTF_TEXTURE_FILTER_NEAREST:
            sampler.min_filter = FilterMode::Nearest;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_LINEAR:
            sampler.min_filter = FilterMode::Linear;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_NEAREST_MIPMAP_NEAREST:
            sampler.min_filter = FilterMode::Nearest;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_LINEAR_MIPMAP_NEAREST:
            sampler.min_filter = FilterMode::Linear;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_NEAREST_MIPMAP_LINEAR:
            sampler.min_filter = FilterMode::Nearest;
            sampler.mipmap_mode = MipmapMode::Linear;
            break;
        case TINYGLTF_TEXTURE_FILTER_LINEAR_MIPMAP_LINEAR:
        default:
            sampler.min_filter = FilterMode::Linear;
            sampler.mipmap_mode = MipmapMode::Linear;
            break;
    }

    const auto addressMode = [](int wrap) {
        switch (wrap) {
            case TINYGLTF_TEXTURE_WRAP_CLAMP_TO_EDGE:
                return AddressMode::ClampToEdge;
            case TINYGLTF_TEXTURE_WRAP_MIRRORED_REPEAT:
                return AddressMode::MirroredRepeat;
            default:
                return AddressMode::Repeat;
        }
    };
    sampler.address_u = addressMode(source.wrapS);
    sampler.address_v = addressMode(source.wrapT);
    sampler.address_w = AddressMode::Repeat;
    return sampler;
}

Expected<std::vector<std::byte>, Error> decodeBase64(
    const std::string& text) {
    const auto value = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') {
            return c - 'A';
        }
        if (c >= 'a' && c <= 'z') {
            return c - 'a' + 26;
        }
        if (c >= '0' && c <= '9') {
            return c - '0' + 52;
        }
        if (c == '+') {
            return 62;
        }
        if (c == '/') {
            return 63;
        }
        return -1;
    };

    std::vector<std::byte> output;
    output.reserve(text.size() * 3 / 4);
    uint32_t accumulator = 0;
    int bits = 0;
    for (unsigned char c : text) {
        if (c == '=') {
            break;
        }
        const int decoded = value(c);
        if (decoded < 0) {
            if (c == '\n' || c == '\r' || c == ' ' || c == '\t') {
                continue;
            }
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: invalid base64 image data"};
        }
        accumulator = (accumulator << 6) | static_cast<uint32_t>(decoded);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            output.push_back(static_cast<std::byte>(
                (accumulator >> bits) & 0xFFu));
        }
    }
    return output;
}

Expected<GltfImage, Error> decodeImage(const tinygltf::Model& model,
                                       size_t image_index,
                                       const std::string& base_dir) {
    if (image_index >= model.images.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: image index is out of range"};
    }
    const tinygltf::Image& source = model.images[image_index];

    unsigned char* decoded = nullptr;
    if (source.bufferView >= 0) {
        if (static_cast<size_t>(source.bufferView) >=
            model.bufferViews.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: image buffer view is invalid"};
        }
        const tinygltf::BufferView& view =
            model.bufferViews[static_cast<size_t>(source.bufferView)];
        if (view.buffer < 0 ||
            static_cast<size_t>(view.buffer) >= model.buffers.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: image buffer is invalid"};
        }
        const tinygltf::Buffer& buffer =
            model.buffers[static_cast<size_t>(view.buffer)];
        if (view.byteOffset + view.byteLength > buffer.data.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: image buffer view is truncated"};
        }
        int width = 0;
        int height = 0;
        int channels = 0;
        decoded = stbi_load_from_memory(
            buffer.data.data() + view.byteOffset,
            static_cast<int>(view.byteLength), &width, &height, &channels,
            4);
        if (decoded == nullptr || width <= 0 || height <= 0) {
            if (decoded != nullptr) {
                stbi_image_free(decoded);
            }
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: failed to decode embedded image " +
                             std::to_string(image_index)};
        }

        GltfImage image;
        image.name = source.name;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        const size_t byte_count = static_cast<size_t>(width) * height * 4u;
        const auto* bytes = reinterpret_cast<const std::byte*>(decoded);
        image.pixels.assign(bytes, bytes + byte_count);
        stbi_image_free(decoded);
        return image;
    }

    if (source.uri.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: image has no uri or buffer view"};
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    const std::string prefix = "data:";
    if (source.uri.rfind(prefix, 0) == 0) {
        const size_t comma = source.uri.find(',');
        if (comma == std::string::npos ||
            source.uri.find(";base64") == std::string::npos) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: only base64 data URIs are "
                         "supported"};
        }
        auto bytes = decodeBase64(source.uri.substr(comma + 1));
        if (!bytes) {
            return bytes.error();
        }
        if (bytes->size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: data URI image is too large"};
        }
        decoded = stbi_load_from_memory(
            reinterpret_cast<const unsigned char*>(bytes->data()),
            static_cast<int>(bytes->size()), &width, &height, &channels, 4);
    } else {
        const std::filesystem::path image_path =
            std::filesystem::path(base_dir) / source.uri;
        decoded = stbi_load(image_path.string().c_str(), &width, &height,
                            &channels, 4);
    }
    if (decoded == nullptr || width <= 0 || height <= 0) {
        if (decoded != nullptr) {
            stbi_image_free(decoded);
        }
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: failed to decode image '" +
                         source.uri + "'"};
    }

    GltfImage image;
    image.name = source.name;
    image.width = static_cast<uint32_t>(width);
    image.height = static_cast<uint32_t>(height);
    const size_t byte_count = static_cast<size_t>(width) * height * 4u;
    const auto* bytes = reinterpret_cast<const std::byte*>(decoded);
    image.pixels.assign(bytes, bytes + byte_count);
    stbi_image_free(decoded);
    return image;
}

}  // namespace

Expected<GltfSceneData, Error> importGltfScene(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::MeshFileNotFound,
                     "importGltfScene: cannot open '" + path + "'"};
    }
    file.close();

    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(skipImageData, nullptr);
    tinygltf::Model model;
    std::string error;
    std::string warning;

    const size_t dot = path.find_last_of('.');
    std::string extension;
    if (dot != std::string::npos) {
        extension = path.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
    }

    bool loaded = false;
    if (extension == ".glb") {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path);
    } else if (extension == ".gltf") {
        loaded = loader.LoadASCIIFromFile(&model, &error, &warning, path);
    } else {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path) ||
                 loader.LoadASCIIFromFile(&model, &error, &warning, path);
    }
    if (!loaded) {
        std::string message = "importGltfScene: failed to load '" + path + "'";
        if (!error.empty()) {
            message += ": " + error;
        }
        return Error{Error::Code::MeshImportFailed, std::move(message)};
    }

    GltfSceneData result;
    result.materials.reserve(model.materials.size());
    for (const tinygltf::Material& material : model.materials) {
        result.materials.push_back(convertMaterial(material));
    }
    result.samplers.reserve(model.samplers.size());
    for (const tinygltf::Sampler& sampler : model.samplers) {
        result.samplers.push_back(convertSampler(sampler));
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
        auto image = decodeImage(model, i, base_dir.string());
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
        if (mesh_index < 0 ||
            static_cast<size_t>(mesh_index) >= model.meshes.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: mesh index is out of range"};
        }
        const tinygltf::Mesh& mesh =
            model.meshes[static_cast<size_t>(mesh_index)];
        for (const tinygltf::Primitive& primitive : mesh.primitives) {
            const int mode = primitive.mode == -1 ? TINYGLTF_MODE_TRIANGLES
                                                  : primitive.mode;
            if (mode != TINYGLTF_MODE_TRIANGLES) {
                return Error{Error::Code::NotImplemented,
                             "importGltfScene: only triangle primitives are "
                             "supported"};
            }

            const auto position_it = primitive.attributes.find("POSITION");
            if (position_it == primitive.attributes.end()) {
                return Error{Error::Code::MeshImportFailed,
                             "importGltfScene: primitive has no POSITION"};
            }
            auto position_accessor =
                makeAccessorView(model, position_it->second);
            if (!position_accessor) {
                return position_accessor.error();
            }
            const AccessorView& position_view = *position_accessor;
            if (position_view.component_type !=
                    TINYGLTF_COMPONENT_TYPE_FLOAT ||
                position_view.component_count != 3) {
                return Error{Error::Code::MeshImportFailed,
                             "importGltfScene: POSITION must be a float VEC3"};
            }

            const auto normal_it = primitive.attributes.find("NORMAL");
            AccessorView normal_view;
            bool has_normals = normal_it != primitive.attributes.end();
            if (has_normals) {
                auto accessor = makeAccessorView(model, normal_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                normal_view = *accessor;
                if (normal_view.component_type !=
                        TINYGLTF_COMPONENT_TYPE_FLOAT ||
                    normal_view.component_count != 3 ||
                    normal_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfScene: NORMAL must be a float "
                                 "VEC3 with the same count as POSITION"};
                }
            }

            const auto texcoord_it = primitive.attributes.find("TEXCOORD_0");
            AccessorView texcoord_view;
            bool has_texcoords = texcoord_it != primitive.attributes.end();
            if (has_texcoords) {
                auto accessor = makeAccessorView(model, texcoord_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                texcoord_view = *accessor;
                if (texcoord_view.component_count != 2 ||
                    texcoord_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfScene: TEXCOORD_0 must be VEC2 "
                                 "with the same count as POSITION"};
                }
            }

            const auto tangent_it = primitive.attributes.find("TANGENT");
            AccessorView tangent_view;
            bool has_tangents = tangent_it != primitive.attributes.end();
            if (has_tangents) {
                auto accessor = makeAccessorView(model, tangent_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                tangent_view = *accessor;
                if (tangent_view.component_type !=
                        TINYGLTF_COMPONENT_TYPE_FLOAT ||
                    tangent_view.component_count != 4 ||
                    tangent_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfScene: TANGENT must be a float "
                                 "VEC4 with the same count as POSITION"};
                }
            }

            const uint32_t base =
                static_cast<uint32_t>(positions.size());
            const glm::mat3 normal_matrix =
                glm::transpose(glm::inverse(glm::mat3(world)));
            const glm::mat3 tangent_matrix = glm::mat3(world);
            const bool mirrored = glm::determinant(tangent_matrix) < 0.0f;

            for (size_t i = 0; i < position_view.count; ++i) {
                const std::byte* element =
                    position_view.data + i * position_view.stride;
                const glm::vec4 local(readComponent(position_view, element, 0),
                                      readComponent(position_view, element, 1),
                                      readComponent(position_view, element, 2),
                                      1.0f);
                positions.push_back(glm::vec3(world * local));

                if (has_normals) {
                    const std::byte* normal_element =
                        normal_view.data + i * normal_view.stride;
                    const glm::vec3 normal(
                        readComponent(normal_view, normal_element, 0),
                        readComponent(normal_view, normal_element, 1),
                        readComponent(normal_view, normal_element, 2));
                    glm::vec3 transformed = normal_matrix * normal;
                    const float length = glm::length(transformed);
                    normals.push_back(length > 0.0f
                                          ? transformed / length
                                          : glm::vec3(0.0f, 0.0f, 1.0f));
                } else {
                    normals.push_back(glm::vec3(0.0f, 0.0f, 1.0f));
                }

                if (has_texcoords) {
                    const std::byte* uv_element =
                        texcoord_view.data + i * texcoord_view.stride;
                    texcoords.emplace_back(
                        readComponent(texcoord_view, uv_element, 0),
                        readComponent(texcoord_view, uv_element, 1));
                } else {
                    texcoords.emplace_back(0.0f, 0.0f);
                }

                if (has_tangents) {
                    const std::byte* tangent_element =
                        tangent_view.data + i * tangent_view.stride;
                    glm::vec3 tangent(
                        readComponent(tangent_view, tangent_element, 0),
                        readComponent(tangent_view, tangent_element, 1),
                        readComponent(tangent_view, tangent_element, 2));
                    tangent = tangent_matrix * tangent;
                    const float length = glm::length(tangent);
                    tangent = length > 0.0f ? tangent / length
                                            : glm::vec3(1.0f, 0.0f, 0.0f);
                    const float sign =
                        readComponent(tangent_view, tangent_element, 3);
                    tangents.emplace_back(tangent,
                                          mirrored ? -sign : sign);
                } else {
                    tangents.emplace_back(1.0f, 0.0f, 0.0f, 1.0f);
                }
            }

            GltfPrimitive gltf_primitive;
            gltf_primitive.first_index =
                static_cast<uint32_t>(indices.size());
            gltf_primitive.material = primitive.material;

            if (primitive.indices >= 0) {
                auto index_accessor =
                    makeAccessorView(model, primitive.indices);
                if (!index_accessor) {
                    return index_accessor.error();
                }
                const AccessorView& index_view = *index_accessor;
                if (index_view.component_count != 1 ||
                    (index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
                     index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT &&
                     index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfScene: indices must be unsigned "
                                 "scalars"};
                }
                for (size_t i = 0; i < index_view.count; ++i) {
                    const uint32_t index = readIndex(index_view, i);
                    if (index >= position_view.count) {
                        return Error{
                            Error::Code::MeshImportFailed,
                            "importGltfScene: index is outside the vertex "
                            "range"};
                    }
                    indices.push_back(base + index);
                }
            } else {
                for (size_t i = 0; i < position_view.count; ++i) {
                    indices.push_back(base + static_cast<uint32_t>(i));
                }
            }

            gltf_primitive.index_count =
                static_cast<uint32_t>(indices.size()) -
                gltf_primitive.first_index;
            if (gltf_primitive.index_count > 0) {
                result.primitives.push_back(gltf_primitive);
            }
        }
        return {};
    };

    std::vector<int> roots;
    if (!model.scenes.empty()) {
        const int scene_index =
            (model.defaultScene >= 0 &&
             static_cast<size_t>(model.defaultScene) < model.scenes.size())
                ? model.defaultScene
                : 0;
        roots = model.scenes[static_cast<size_t>(scene_index)].nodes;
    }
    if (roots.empty()) {
        for (size_t i = 0; i < model.nodes.size(); ++i) {
            if (model.nodes[i].mesh >= 0) {
                roots.push_back(static_cast<int>(i));
            }
        }
    }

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
        const glm::mat4 world = parent * nodeTransform(node);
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


Expected<GltfSceneGraphData, Error> importGltfSceneGraph(
    const std::string& path) {
    auto scene_result = importGltfScene(path);
    if (!scene_result) {
        return scene_result.error();
    }

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::MeshFileNotFound,
                     "importGltfSceneGraph: cannot open '" + path + "'"};
    }
    file.close();

    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(skipImageData, nullptr);
    tinygltf::Model model;
    std::string error;
    std::string warning;

    const size_t dot = path.find_last_of('.');
    std::string extension;
    if (dot != std::string::npos) {
        extension = path.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
    }
    bool loaded = false;
    if (extension == ".glb") {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path);
    } else if (extension == ".gltf") {
        loaded = loader.LoadASCIIFromFile(&model, &error, &warning, path);
    } else {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path) ||
                 loader.LoadASCIIFromFile(&model, &error, &warning, path);
    }
    if (!loaded) {
        std::string message =
            "importGltfSceneGraph: failed to load '" + path + "'";
        if (!error.empty()) {
            message += ": " + error;
        }
        return Error{Error::Code::MeshImportFailed, std::move(message)};
    }

    GltfSceneGraphData result;
    result.materials = std::move(scene_result->materials);
    result.textures = std::move(scene_result->textures);
    result.samplers = std::move(scene_result->samplers);
    result.images = std::move(scene_result->images);

    const auto append_mesh = [&](int mesh_index)
        -> Expected<GltfNodeMesh, Error> {
        if (mesh_index < 0 ||
            static_cast<size_t>(mesh_index) >= model.meshes.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfSceneGraph: mesh index is out of range"};
        }
        const tinygltf::Mesh& source_mesh =
            model.meshes[static_cast<size_t>(mesh_index)];
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<glm::vec2> texcoords;
        std::vector<uint32_t> indices;
        GltfNodeMesh node_mesh;

        for (const tinygltf::Primitive& primitive :
             source_mesh.primitives) {
            const int mode = primitive.mode == -1 ? TINYGLTF_MODE_TRIANGLES
                                                  : primitive.mode;
            if (mode != TINYGLTF_MODE_TRIANGLES) {
                return Error{Error::Code::NotImplemented,
                             "importGltfSceneGraph: only triangles are "
                             "supported"};
            }
            const auto position_it = primitive.attributes.find("POSITION");
            if (position_it == primitive.attributes.end()) {
                return Error{Error::Code::MeshImportFailed,
                             "importGltfSceneGraph: primitive has no "
                             "POSITION"};
            }
            auto position_accessor =
                makeAccessorView(model, position_it->second);
            if (!position_accessor) {
                return position_accessor.error();
            }
            const AccessorView& position_view = *position_accessor;
            if (position_view.component_type !=
                    TINYGLTF_COMPONENT_TYPE_FLOAT ||
                position_view.component_count != 3) {
                return Error{Error::Code::MeshImportFailed,
                             "importGltfSceneGraph: POSITION must be a float "
                             "VEC3"};
            }

            const auto normal_it = primitive.attributes.find("NORMAL");
            AccessorView normal_view;
            const bool has_normals =
                normal_it != primitive.attributes.end();
            if (has_normals) {
                auto accessor = makeAccessorView(model, normal_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                normal_view = *accessor;
                if (normal_view.component_type !=
                        TINYGLTF_COMPONENT_TYPE_FLOAT ||
                    normal_view.component_count != 3 ||
                    normal_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfSceneGraph: NORMAL must be a "
                                 "float VEC3"};
                }
            }

            const auto texcoord_it =
                primitive.attributes.find("TEXCOORD_0");
            AccessorView texcoord_view;
            const bool has_texcoords =
                texcoord_it != primitive.attributes.end();
            if (has_texcoords) {
                auto accessor = makeAccessorView(model, texcoord_it->second);
                if (!accessor) {
                    return accessor.error();
                }
                texcoord_view = *accessor;
                if (texcoord_view.component_count != 2 ||
                    texcoord_view.count != position_view.count) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfSceneGraph: TEXCOORD_0 must be "
                                 "VEC2"};
                }
            }

            const uint32_t base =
                static_cast<uint32_t>(positions.size());
            for (size_t i = 0; i < position_view.count; ++i) {
                const std::byte* element =
                    position_view.data + i * position_view.stride;
                positions.emplace_back(
                    readComponent(position_view, element, 0),
                    readComponent(position_view, element, 1),
                    readComponent(position_view, element, 2));
                if (has_normals) {
                    const std::byte* normal_element =
                        normal_view.data + i * normal_view.stride;
                    normals.emplace_back(
                        readComponent(normal_view, normal_element, 0),
                        readComponent(normal_view, normal_element, 1),
                        readComponent(normal_view, normal_element, 2));
                } else {
                    normals.emplace_back(0.0f, 0.0f, 1.0f);
                }
                if (has_texcoords) {
                    const std::byte* uv_element =
                        texcoord_view.data + i * texcoord_view.stride;
                    texcoords.emplace_back(
                        readComponent(texcoord_view, uv_element, 0),
                        readComponent(texcoord_view, uv_element, 1));
                } else {
                    texcoords.emplace_back(0.0f, 0.0f);
                }
            }

            GltfPrimitive gltf_primitive;
            gltf_primitive.first_index =
                static_cast<uint32_t>(indices.size());
            gltf_primitive.material = primitive.material;
            if (primitive.indices >= 0) {
                auto index_accessor =
                    makeAccessorView(model, primitive.indices);
                if (!index_accessor) {
                    return index_accessor.error();
                }
                const AccessorView& index_view = *index_accessor;
                if (index_view.component_count != 1 ||
                    (index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
                     index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT &&
                     index_view.component_type !=
                         TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importGltfSceneGraph: invalid indices"};
                }
                for (size_t i = 0; i < index_view.count; ++i) {
                    const uint32_t index = readIndex(index_view, i);
                    if (index >= position_view.count) {
                        return Error{Error::Code::MeshImportFailed,
                                     "importGltfSceneGraph: index out of "
                                     "range"};
                    }
                    indices.push_back(base + index);
                }
            } else {
                for (size_t i = 0; i < position_view.count; ++i) {
                    indices.push_back(base + static_cast<uint32_t>(i));
                }
            }
            gltf_primitive.index_count =
                static_cast<uint32_t>(indices.size()) -
                gltf_primitive.first_index;
            if (gltf_primitive.index_count > 0) {
                node_mesh.primitives.push_back(gltf_primitive);
            }
        }

        if (positions.empty() || indices.empty()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfSceneGraph: mesh has no geometry"};
        }
        node_mesh.mesh = mesh_data::fromPositionsNormalsTexcoords(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec3>(normals),
            std::span<const glm::vec2>(texcoords));
        node_mesh.mesh.indices = std::move(indices);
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
        node.local_transform = nodeTransform(source);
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
