#include "GltfMeshBuilder.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <tiny_gltf.h>

#include "GltfAccessor.h"

namespace loom::detail::gltf {

Expected<MeshBuildData, Error> buildMeshData(
    const tinygltf::Model& model, int mesh_index, const glm::mat4& world,
    bool import_texcoords, bool import_tangents,
    std::string_view context) {
    const auto fail = [&](Error::Code code, std::string_view message) {
        return Error{code, std::string(context) + ": " + std::string(message)};
    };
    if (mesh_index < 0 || static_cast<size_t>(mesh_index) >= model.meshes.size()) {
        return fail(Error::Code::MeshImportFailed, "mesh index is out of range");
    }
    MeshBuildData result;
    const tinygltf::Mesh& mesh = model.meshes[static_cast<size_t>(mesh_index)];
    const glm::mat3 normal_matrix = glm::transpose(glm::inverse(glm::mat3(world)));
    const glm::mat3 tangent_matrix = glm::mat3(world);
    const bool mirrored = glm::determinant(tangent_matrix) < 0.0f;
    for (const tinygltf::Primitive& primitive : mesh.primitives) {
        const int mode = primitive.mode == -1 ? TINYGLTF_MODE_TRIANGLES : primitive.mode;
        if (mode != TINYGLTF_MODE_TRIANGLES) {
            return fail(Error::Code::NotImplemented, "only triangle primitives are supported");
        }
        const auto position_it = primitive.attributes.find("POSITION");
        if (position_it == primitive.attributes.end()) {
            return fail(Error::Code::MeshImportFailed, "primitive has no POSITION");
        }
        auto position_accessor = makeAccessorView(model, position_it->second);
        if (!position_accessor) return position_accessor.error();
        const AccessorView& position_view = *position_accessor;
        if (position_view.component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
            position_view.component_count != 3) {
            return fail(Error::Code::MeshImportFailed, "POSITION must be a float VEC3");
        }
        const auto normal_it = primitive.attributes.find("NORMAL");
        AccessorView normal_view;
        const bool has_normals = normal_it != primitive.attributes.end();
        if (has_normals) {
            auto accessor = makeAccessorView(model, normal_it->second);
            if (!accessor) return accessor.error();
            normal_view = *accessor;
            if (normal_view.component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
                normal_view.component_count != 3 || normal_view.count != position_view.count) {
                return fail(Error::Code::MeshImportFailed, "NORMAL must be a float VEC3");
            }
        }
        const auto texcoord_it = primitive.attributes.find("TEXCOORD_0");
        AccessorView texcoord_view;
        const bool has_texcoords = import_texcoords && texcoord_it != primitive.attributes.end();
        if (has_texcoords) {
            auto accessor = makeAccessorView(model, texcoord_it->second);
            if (!accessor) return accessor.error();
            texcoord_view = *accessor;
            if (texcoord_view.component_count != 2 || texcoord_view.count != position_view.count) {
                return fail(Error::Code::MeshImportFailed, "TEXCOORD_0 must be VEC2");
            }
        }
        const auto tangent_it = primitive.attributes.find("TANGENT");
        AccessorView tangent_view;
        const bool has_tangents = import_tangents && tangent_it != primitive.attributes.end();
        if (has_tangents) {
            auto accessor = makeAccessorView(model, tangent_it->second);
            if (!accessor) return accessor.error();
            tangent_view = *accessor;
            if (tangent_view.component_type != TINYGLTF_COMPONENT_TYPE_FLOAT ||
                tangent_view.component_count != 4 || tangent_view.count != position_view.count) {
                return fail(Error::Code::MeshImportFailed, "TANGENT must be a float VEC4");
            }
        }
        const uint32_t base = static_cast<uint32_t>(result.positions.size());
        for (size_t i = 0; i < position_view.count; ++i) {
            const std::byte* element = position_view.data + i * position_view.stride;
            const glm::vec4 local(readComponent(position_view, element, 0),
                                  readComponent(position_view, element, 1),
                                  readComponent(position_view, element, 2), 1.0f);
            result.positions.push_back(glm::vec3(world * local));
            if (has_normals) {
                const std::byte* normal_element = normal_view.data + i * normal_view.stride;
                const glm::vec3 normal(readComponent(normal_view, normal_element, 0),
                                       readComponent(normal_view, normal_element, 1),
                                       readComponent(normal_view, normal_element, 2));
                glm::vec3 transformed = normal_matrix * normal;
                const float length = glm::length(transformed);
                result.normals.push_back(length > 0.0f ? transformed / length : glm::vec3(0.0f, 0.0f, 1.0f));
            } else {
                result.normals.push_back(glm::vec3(0.0f, 0.0f, 1.0f));
            }
            if (import_texcoords) {
                if (has_texcoords) {
                    const std::byte* uv_element = texcoord_view.data + i * texcoord_view.stride;
                    result.texcoords.emplace_back(readComponent(texcoord_view, uv_element, 0),
                                                  readComponent(texcoord_view, uv_element, 1));
                } else {
                    result.texcoords.emplace_back(0.0f, 0.0f);
                }
            }
            if (import_tangents) {
                if (has_tangents) {
                    const std::byte* tangent_element = tangent_view.data + i * tangent_view.stride;
                    glm::vec3 tangent(readComponent(tangent_view, tangent_element, 0),
                                      readComponent(tangent_view, tangent_element, 1),
                                      readComponent(tangent_view, tangent_element, 2));
                    tangent = tangent_matrix * tangent;
                    const float length = glm::length(tangent);
                    tangent = length > 0.0f ? tangent / length : glm::vec3(1.0f, 0.0f, 0.0f);
                    const float sign = readComponent(tangent_view, tangent_element, 3);
                    result.tangents.emplace_back(tangent, mirrored ? -sign : sign);
                } else {
                    result.tangents.emplace_back(1.0f, 0.0f, 0.0f, 1.0f);
                }
            }
        }
        GltfPrimitive built_primitive;
        built_primitive.first_index = static_cast<uint32_t>(result.indices.size());
        built_primitive.material = primitive.material;
        if (primitive.indices >= 0) {
            auto index_accessor = makeAccessorView(model, primitive.indices);
            if (!index_accessor) return index_accessor.error();
            const AccessorView& index_view = *index_accessor;
            if (index_view.component_count != 1 ||
                (index_view.component_type != TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
                 index_view.component_type != TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT &&
                 index_view.component_type != TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)) {
                return fail(Error::Code::MeshImportFailed, "indices must be unsigned scalars");
            }
            for (size_t i = 0; i < index_view.count; ++i) {
                const uint32_t index = readIndex(index_view, i);
                if (index >= position_view.count) {
                    return fail(Error::Code::MeshImportFailed, "index is outside the vertex range");
                }
                result.indices.push_back(base + index);
            }
        } else {
            for (size_t i = 0; i < position_view.count; ++i) {
                result.indices.push_back(base + static_cast<uint32_t>(i));
            }
        }
        built_primitive.index_count = static_cast<uint32_t>(result.indices.size()) - built_primitive.first_index;
        if (built_primitive.index_count > 0) result.primitives.push_back(built_primitive);
    }
    return result;
}

}  // namespace loom::detail::gltf
