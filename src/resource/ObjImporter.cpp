#include <loom/import/Obj.h>

#include <tiny_obj_loader.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom {
namespace {

struct ObjVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
};

uint64_t vertexKey(int vertex_index, int normal_index) noexcept {
    const uint32_t vertex = static_cast<uint32_t>(vertex_index);
    const uint32_t normal =
        normal_index < 0 ? 0xFFFFFFFFu : static_cast<uint32_t>(normal_index);
    return (static_cast<uint64_t>(vertex) << 32) | normal;
}

}  // namespace

Expected<MeshData, Error> importObj(const std::string& path,
                                    const ObjImportOptions& options) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::MeshFileNotFound,
                     "importObj: cannot open '" + path + "'"};
    }
    file.close();

    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn;
    std::string error;
    const bool loaded =
        tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &error,
                         path.c_str(), nullptr, options.triangulate);
    if (!loaded) {
        return Error{Error::Code::MeshImportFailed,
                     "importObj: failed to parse '" + path + "': " + error};
    }

    std::vector<ObjVertex> vertices;
    std::vector<uint32_t> indices;
    std::unordered_map<uint64_t, uint32_t> vertex_cache;

    for (const tinyobj::shape_t& shape : shapes) {
        size_t offset = 0;
        for (const uint8_t face_vertices : shape.mesh.num_face_vertices) {
            if (!options.triangulate && face_vertices != 3) {
                return Error{Error::Code::MeshImportFailed,
                             "importObj: non-triangular face in '" + path +
                                 "' (enable triangulate)"};
            }
            for (uint8_t corner = 0; corner < face_vertices; ++corner) {
                const tinyobj::index_t& index =
                    shape.mesh.indices[offset + corner];
                if (index.vertex_index < 0 ||
                    static_cast<size_t>(index.vertex_index) * 3 + 2 >=
                        attrib.vertices.size()) {
                    return Error{Error::Code::MeshImportFailed,
                                 "importObj: invalid vertex index in '" +
                                     path + "'"};
                }

                const uint64_t key =
                    vertexKey(index.vertex_index, index.normal_index);
                auto found = vertex_cache.find(key);
                if (found != vertex_cache.end()) {
                    indices.push_back(found->second);
                    continue;
                }

                ObjVertex vertex;
                vertex.position = glm::vec3(
                    attrib.vertices[index.vertex_index * 3 + 0],
                    attrib.vertices[index.vertex_index * 3 + 1],
                    attrib.vertices[index.vertex_index * 3 + 2]);
                if (index.normal_index >= 0 &&
                    static_cast<size_t>(index.normal_index * 3 + 2) <
                        attrib.normals.size()) {
                    vertex.normal = glm::vec3(
                        attrib.normals[index.normal_index * 3 + 0],
                        attrib.normals[index.normal_index * 3 + 1],
                        attrib.normals[index.normal_index * 3 + 2]);
                }

                const uint32_t vertex_index =
                    static_cast<uint32_t>(vertices.size());
                vertices.push_back(vertex);
                vertex_cache.emplace(key, vertex_index);
                indices.push_back(vertex_index);
            }
            offset += face_vertices;
        }
    }

    if (vertices.empty() || indices.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importObj: '" + path + "' contains no geometry"};
    }

    VertexLayout layout{};
    layout.stride = static_cast<uint32_t>(sizeof(ObjVertex));
    layout.attributes = {
        VertexAttribute{0, VertexFormat::FLOAT3,
                        static_cast<uint32_t>(offsetof(ObjVertex, position))},
        VertexAttribute{1, VertexFormat::FLOAT3,
                        static_cast<uint32_t>(offsetof(ObjVertex, normal))},
    };

    MeshData mesh = mesh_data::fromInterleavedIndexed(
        std::span<const ObjVertex>(vertices.data(), vertices.size()),
        std::span<const uint32_t>(indices.data(), indices.size()), layout);
    if (mesh.vertex_data.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importObj: imported geometry failed validation"};
    }
    return mesh;
}

}  // namespace loom
