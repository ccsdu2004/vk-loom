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

Expected<SkinnedGltfData, ImportError> importSkinnedGLTF(const std::string& path) {
    auto loaded = detail::gltf::loadGltfModel(path, "importSkinnedGLTF");
    if (!loaded) {
        return loaded.error();
    }
    const tinygltf::Model& model = *loaded;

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

    const std::vector<int> roots = detail::gltf::sceneRoots(model);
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

    auto position_accessor =
        detail::gltf::makeAccessorView(model, position_it->second);
    auto joint_accessor =
        detail::gltf::makeAccessorView(model, joint_it->second);
    auto weight_accessor =
        detail::gltf::makeAccessorView(model, weight_it->second);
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

    detail::gltf::AccessorView normal_view;
    const auto normal_it = primitive.attributes.find("NORMAL");
    if (normal_it != primitive.attributes.end()) {
        auto accessor =
            detail::gltf::makeAccessorView(model, normal_it->second);
        if (!accessor) return accessor.error();
        normal_view = *accessor;
        if (normal_view.component_count != 3 ||
            normal_view.count != position_accessor->count) {
            return Error{Error::Code::MeshImportFailed,
                         "importSkinnedGLTF: NORMAL must be VEC3"};
        }
    }
    detail::gltf::AccessorView uv_view;
    const auto uv_it = primitive.attributes.find("TEXCOORD_0");
    if (uv_it != primitive.attributes.end()) {
        auto accessor =
            detail::gltf::makeAccessorView(model, uv_it->second);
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
            detail::gltf::readComponent(*position_accessor, position_element, 0),
            detail::gltf::readComponent(*position_accessor, position_element, 1),
            detail::gltf::readComponent(*position_accessor, position_element, 2));
        positions.push_back(position);
        std::memcpy(vertices.data() + i * 52 + 0, &position.x, 4);
        std::memcpy(vertices.data() + i * 52 + 4, &position.y, 4);
        std::memcpy(vertices.data() + i * 52 + 8, &position.z, 4);

        glm::vec3 normal(0.0f, 0.0f, 1.0f);
        if (normal_it != primitive.attributes.end()) {
            const std::byte* element =
                normal_view.data + i * normal_view.stride;
            normal = glm::vec3(
                detail::gltf::readComponent(normal_view, element, 0),
                detail::gltf::readComponent(normal_view, element, 1),
                detail::gltf::readComponent(normal_view, element, 2));
        }
        std::memcpy(vertices.data() + i * 52 + 12, &normal.x, 4);
        std::memcpy(vertices.data() + i * 52 + 16, &normal.y, 4);
        std::memcpy(vertices.data() + i * 52 + 20, &normal.z, 4);

        glm::vec2 uv(0.0f);
        if (uv_it != primitive.attributes.end()) {
            const std::byte* element = uv_view.data + i * uv_view.stride;
            uv = glm::vec2(
                detail::gltf::readComponent(uv_view, element, 0),
                detail::gltf::readComponent(uv_view, element, 1));
        }
        std::memcpy(vertices.data() + i * 52 + 24, &uv.x, 4);
        std::memcpy(vertices.data() + i * 52 + 28, &uv.y, 4);

        const std::byte* joint_element =
            joint_accessor->data + i * joint_accessor->stride;
        const std::byte* weight_element =
            weight_accessor->data + i * weight_accessor->stride;
        for (int component = 0; component < 4; ++component) {
            const uint8_t joint = static_cast<uint8_t>(
                detail::gltf::readComponent(*joint_accessor, joint_element,
                                            static_cast<size_t>(component)));
            vertices[i * 52 + 32 + component] =
                static_cast<std::byte>(joint);
        }
        glm::vec4 weights(
            detail::gltf::readComponent(*weight_accessor, weight_element, 0),
            detail::gltf::readComponent(*weight_accessor, weight_element, 1),
            detail::gltf::readComponent(*weight_accessor, weight_element, 2),
            detail::gltf::readComponent(*weight_accessor, weight_element, 3));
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
        auto index_accessor =
            detail::gltf::makeAccessorView(model, primitive.indices);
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
            const uint32_t index =
                detail::gltf::readIndex(*index_accessor, i);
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
        auto accessor =
            detail::gltf::makeAccessorView(model, skin.inverseBindMatrices);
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
                    matrix[column][row] = detail::gltf::readComponent(
                        *accessor, element,
                        static_cast<size_t>(column * 4 + row));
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
            auto input =
                detail::gltf::makeAccessorView(model, source_sampler.input);
            auto output =
                detail::gltf::makeAccessorView(model, source_sampler.output);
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
                sampler.times.push_back(
                    detail::gltf::readComponent(*input, element, 0));
            }
            sampler.values.reserve(input->count);
            for (size_t i = 0; i < input->count; ++i) {
                const std::byte* element = output->data + i * output->stride;
                glm::vec4 value(0.0f);
                for (size_t component = 0; component < components;
                     ++component) {
                    value[component] =
                        detail::gltf::readComponent(*output, element,
                                                    component);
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

}  // namespace loom
