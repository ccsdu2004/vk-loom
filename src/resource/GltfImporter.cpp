#include <loom/import/Gltf.h>

#include <tiny_gltf.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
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

}  // namespace loom
