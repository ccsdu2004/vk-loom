#include <loom_ext/geometry/Primitives.h>

#include <cmath>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace loom::geometry {
namespace {

constexpr float kPi = 3.14159265359f;

GeometryError invalid(GeometryErrorCode code, const char* message) {
    return GeometryError{code, message};
}

GeometryError meshError(const char* primitive, const Error& error) {
    return GeometryError{GeometryErrorCode::MeshValidationFailed,
                         std::string(primitive) + ": " + error.message};
}

Expected<MeshData, GeometryError> buildMesh(
    const char* name, std::vector<glm::vec3> positions,
    std::vector<glm::vec3> normals, std::vector<glm::vec2> texcoords,
    std::vector<uint32_t> indices, bool with_normals, bool with_texcoords) {
    Expected<MeshData, Error> built = [&] {
        if (with_normals && with_texcoords) {
            return mesh_data::tryFromPositionsNormalsTexcoords(
                std::span<const glm::vec3>(positions),
                std::span<const glm::vec3>(normals),
                std::span<const glm::vec2>(texcoords));
        }
        if (with_normals) {
            return mesh_data::tryFromPositionsNormals(
                std::span<const glm::vec3>(positions),
                std::span<const glm::vec3>(normals));
        }
        if (with_texcoords) {
            return mesh_data::tryFromPositionsTexcoords(
                std::span<const glm::vec3>(positions),
                std::span<const glm::vec2>(texcoords));
        }
        return mesh_data::tryFromPositions(
            std::span<const glm::vec3>(positions));
    }();

    if (!built) {
        return meshError(name, built.error());
    }

    built->indices = std::move(indices);
    if (auto valid = built->validate(); !valid) {
        return meshError(name, valid.error());
    }
    return std::move(*built);
}

}  // namespace

Expected<MeshData, GeometryError> makeTriangle(
    const TriangleOptions& options) {
    const std::vector<glm::vec3> positions = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    const std::vector<glm::vec3> normals = {
        {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f},
    };
    const std::vector<glm::vec2> texcoords = {
        {0.5f, 0.0f},
        {1.0f, 1.0f},
        {0.0f, 1.0f},
    };
    std::vector<uint32_t> indices = {0, 1, 2};
    return buildMesh("makeTriangle", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeQuad(const QuadOptions& options) {
    if (options.width <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidWidth,
                       "QuadOptions::width must be > 0");
    }
    if (options.depth <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidDepth,
                       "QuadOptions::depth must be > 0");
    }

    const float half_width = options.width * 0.5f;
    const float half_depth = options.depth * 0.5f;
    const std::vector<glm::vec3> positions = {
        {-half_width, 0.0f, -half_depth},
        {half_width, 0.0f, -half_depth},
        {-half_width, 0.0f, half_depth},
        {half_width, 0.0f, half_depth},
    };
    const std::vector<glm::vec3> normals = {
        {0.0f, 1.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
    };
    const std::vector<glm::vec2> texcoords = {
        {0.0f, 0.0f},
        {1.0f, 0.0f},
        {0.0f, 1.0f},
        {1.0f, 1.0f},
    };
    std::vector<uint32_t> indices = {0, 2, 1, 0, 3, 2};
    return buildMesh("makeQuad", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeCube(const CubeOptions& options) {
    if (options.size <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidSize,
                       "CubeOptions::size must be > 0");
    }

    const float h = options.size * 0.5f;
    const std::vector<glm::vec3> positions = {
        {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h},
        {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h},
        {h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h},
        {-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h},
        {-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h},
        {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h},
    };
    const std::vector<glm::vec3> normals = {
        {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f},
        {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f},
        {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f},
        {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
        {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
        {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f},
        {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f},
    };
    const std::vector<glm::vec2> texcoords = {
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
        {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f},
    };

    std::vector<uint32_t> indices;
    indices.reserve(36);
    for (uint32_t face = 0; face < 6; ++face) {
        const uint32_t base = face * 4;
        const uint32_t face_indices[6] = {
            base, base + 1, base + 2, base, base + 2, base + 3};
        indices.insert(indices.end(), face_indices, face_indices + 6);
    }

    return buildMesh("makeCube", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makePlane(const PlaneOptions& options) {
    if (options.width <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidWidth,
                       "PlaneOptions::width must be > 0");
    }
    if (options.depth <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidDepth,
                       "PlaneOptions::depth must be > 0");
    }
    if (options.segments_x == 0) {
        return invalid(GeometryErrorCode::InvalidSegmentsX,
                       "PlaneOptions::segments_x must be >= 1");
    }
    if (options.segments_z == 0) {
        return invalid(GeometryErrorCode::InvalidSegmentsZ,
                       "PlaneOptions::segments_z must be >= 1");
    }

    const uint32_t cols = options.segments_x + 1;
    const uint32_t rows = options.segments_z + 1;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    positions.reserve(cols * rows);
    normals.reserve(cols * rows);
    texcoords.reserve(cols * rows);

    for (uint32_t z = 0; z < rows; ++z) {
        const float v = static_cast<float>(z) /
                        static_cast<float>(options.segments_z);
        for (uint32_t x = 0; x < cols; ++x) {
            const float u = static_cast<float>(x) /
                            static_cast<float>(options.segments_x);
            positions.emplace_back((u - 0.5f) * options.width, 0.0f,
                                   (v - 0.5f) * options.depth);
            normals.emplace_back(0.0f, 1.0f, 0.0f);
            texcoords.emplace_back(u, v);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.segments_x * options.segments_z * 6);
    for (uint32_t z = 0; z < options.segments_z; ++z) {
        for (uint32_t x = 0; x < options.segments_x; ++x) {
            const uint32_t a = z * cols + x;
            const uint32_t b = a + 1;
            const uint32_t d = a + cols;
            const uint32_t c = d + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    if (options.with_tangents) {
        if (!options.with_normals || !options.with_texcoords) {
            return invalid(GeometryErrorCode::MeshValidationFailed,
                           "PlaneOptions::with_tangents requires normals and "
                           "texcoords");
        }
        std::vector<glm::vec4> tangents(
            positions.size(), glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
        auto built = mesh_data::tryFromPositionsNormalsTexcoordsTangents(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec3>(normals),
            std::span<const glm::vec2>(texcoords),
            std::span<const glm::vec4>(tangents));
        if (!built) {
            return meshError("makePlane", built.error());
        }
        built->indices = std::move(indices);
        if (auto valid = built->validate(); !valid) {
            return meshError("makePlane", valid.error());
        }
        return std::move(*built);
    }

    return buildMesh("makePlane", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeCircle(const CircleOptions& options) {
    if (options.radius <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidRadius,
                       "CircleOptions::radius must be > 0");
    }
    if (options.segments < 3) {
        return invalid(GeometryErrorCode::InvalidSegments,
                       "CircleOptions::segments must be >= 3");
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    positions.reserve(options.segments + 1);
    normals.reserve(options.segments + 1);
    texcoords.reserve(options.segments + 1);

    positions.emplace_back(0.0f, 0.0f, 0.0f);
    normals.emplace_back(0.0f, 1.0f, 0.0f);
    texcoords.emplace_back(0.5f, 0.5f);
    for (uint32_t i = 0; i < options.segments; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) /
                            static_cast<float>(options.segments);
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        positions.emplace_back(x * options.radius, 0.0f,
                               z * options.radius);
        normals.emplace_back(0.0f, 1.0f, 0.0f);
        texcoords.emplace_back(0.5f + 0.5f * x, 0.5f + 0.5f * z);
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.segments * 3);
    for (uint32_t i = 0; i < options.segments; ++i) {
        const uint32_t current = i + 1;
        const uint32_t next = (i + 1) % options.segments + 1;
        indices.push_back(0);
        indices.push_back(next);
        indices.push_back(current);
    }

    return buildMesh("makeCircle", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeEllipse(const EllipseOptions& options) {
    if (options.radius_x <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidRadiusX,
                       "EllipseOptions::radius_x must be > 0");
    }
    if (options.radius_z <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidRadiusZ,
                       "EllipseOptions::radius_z must be > 0");
    }
    if (options.segments < 3) {
        return invalid(GeometryErrorCode::InvalidSegments,
                       "EllipseOptions::segments must be >= 3");
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    positions.reserve(options.segments + 1);
    normals.reserve(options.segments + 1);
    texcoords.reserve(options.segments + 1);

    positions.emplace_back(0.0f, 0.0f, 0.0f);
    normals.emplace_back(0.0f, 1.0f, 0.0f);
    texcoords.emplace_back(0.5f, 0.5f);
    for (uint32_t i = 0; i < options.segments; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) /
                            static_cast<float>(options.segments);
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        positions.emplace_back(x * options.radius_x, 0.0f,
                               z * options.radius_z);
        normals.emplace_back(0.0f, 1.0f, 0.0f);
        texcoords.emplace_back(0.5f + 0.5f * x, 0.5f + 0.5f * z);
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.segments * 3);
    for (uint32_t i = 0; i < options.segments; ++i) {
        const uint32_t current = i + 1;
        const uint32_t next = (i + 1) % options.segments + 1;
        indices.push_back(0);
        indices.push_back(next);
        indices.push_back(current);
    }

    return buildMesh("makeEllipse", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeSphere(const SphereOptions& options) {
    if (options.radius <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidRadius,
                       "SphereOptions::radius must be > 0");
    }
    if (options.segments < 3) {
        return invalid(GeometryErrorCode::InvalidSegments,
                       "SphereOptions::segments must be >= 3");
    }
    if (options.rings < 2) {
        return invalid(GeometryErrorCode::InvalidRings,
                       "SphereOptions::rings must be >= 2");
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const uint32_t cols = options.segments + 1;
    const uint32_t rows = options.rings + 1;
    positions.reserve(cols * rows);
    normals.reserve(cols * rows);
    texcoords.reserve(cols * rows);

    for (uint32_t ring = 0; ring < rows; ++ring) {
        const float v = static_cast<float>(ring) /
                        static_cast<float>(options.rings);
        const float phi = kPi * v;
        for (uint32_t segment = 0; segment < cols; ++segment) {
            const float u = static_cast<float>(segment) /
                            static_cast<float>(options.segments);
            const float theta = 2.0f * kPi * u;
            const glm::vec3 normal(
                std::sin(phi) * std::cos(theta), std::cos(phi),
                std::sin(phi) * std::sin(theta));
            positions.push_back(normal * options.radius);
            normals.push_back(normal);
            texcoords.emplace_back(u, 1.0f - v);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.rings * options.segments * 6);
    for (uint32_t ring = 0; ring < options.rings; ++ring) {
        for (uint32_t segment = 0; segment < options.segments; ++segment) {
            const uint32_t a = ring * cols + segment;
            const uint32_t b = a + cols;
            const uint32_t c = b + 1;
            const uint32_t d = a + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    return buildMesh("makeSphere", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeCylinder(
    const CylinderOptions& options) {
    if (options.radius <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidRadius,
                       "CylinderOptions::radius must be > 0");
    }
    if (options.height <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidHeight,
                       "CylinderOptions::height must be > 0");
    }
    if (options.segments < 3) {
        return invalid(GeometryErrorCode::InvalidSegments,
                       "CylinderOptions::segments must be >= 3");
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const float half_height = options.height * 0.5f;
    const uint32_t side_cols = options.segments + 1;
    positions.reserve(side_cols * 2 +
                      (options.caps ? options.segments * 2 + 2 : 0));
    normals.reserve(positions.capacity());
    texcoords.reserve(positions.capacity());

    for (uint32_t i = 0; i < side_cols; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(options.segments);
        const float angle = 2.0f * kPi * u;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        positions.emplace_back(x * options.radius, -half_height,
                               z * options.radius);
        normals.emplace_back(x, 0.0f, z);
        texcoords.emplace_back(u, 1.0f);
        positions.emplace_back(x * options.radius, half_height,
                               z * options.radius);
        normals.emplace_back(x, 0.0f, z);
        texcoords.emplace_back(u, 0.0f);
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.segments * 6 +
                    (options.caps ? options.segments * 6 : 0));
    for (uint32_t i = 0; i < options.segments; ++i) {
        const uint32_t a = i * 2;
        const uint32_t b = a + 1;
        const uint32_t c = a + 2;
        const uint32_t d = a + 3;
        const uint32_t quad[6] = {a, b, d, a, d, c};
        indices.insert(indices.end(), quad, quad + 6);
    }

    if (options.caps) {
        const uint32_t bottom_center =
            static_cast<uint32_t>(positions.size());
        positions.emplace_back(0.0f, -half_height, 0.0f);
        normals.emplace_back(0.0f, -1.0f, 0.0f);
        texcoords.emplace_back(0.5f, 0.5f);

        const uint32_t bottom_ring =
            static_cast<uint32_t>(positions.size());
        for (uint32_t i = 0; i < options.segments; ++i) {
            const float angle = 2.0f * kPi * static_cast<float>(i) /
                                static_cast<float>(options.segments);
            const float x = std::cos(angle);
            const float z = std::sin(angle);
            positions.emplace_back(x * options.radius, -half_height,
                                   z * options.radius);
            normals.emplace_back(0.0f, -1.0f, 0.0f);
            texcoords.emplace_back(0.5f + 0.5f * x, 0.5f + 0.5f * z);
        }

        const uint32_t top_center =
            static_cast<uint32_t>(positions.size());
        positions.emplace_back(0.0f, half_height, 0.0f);
        normals.emplace_back(0.0f, 1.0f, 0.0f);
        texcoords.emplace_back(0.5f, 0.5f);

        const uint32_t top_ring =
            static_cast<uint32_t>(positions.size());
        for (uint32_t i = 0; i < options.segments; ++i) {
            const float angle = 2.0f * kPi * static_cast<float>(i) /
                                static_cast<float>(options.segments);
            const float x = std::cos(angle);
            const float z = std::sin(angle);
            positions.emplace_back(x * options.radius, half_height,
                                   z * options.radius);
            normals.emplace_back(0.0f, 1.0f, 0.0f);
            texcoords.emplace_back(0.5f + 0.5f * x, 0.5f + 0.5f * z);
        }

        for (uint32_t i = 0; i < options.segments; ++i) {
            const uint32_t next = (i + 1) % options.segments;
            indices.push_back(bottom_center);
            indices.push_back(bottom_ring + i);
            indices.push_back(bottom_ring + next);
            indices.push_back(top_center);
            indices.push_back(top_ring + next);
            indices.push_back(top_ring + i);
        }
    }

    return buildMesh("makeCylinder", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeCone(const ConeOptions& options) {
    if (options.radius <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidRadius,
                       "ConeOptions::radius must be > 0");
    }
    if (options.height <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidHeight,
                       "ConeOptions::height must be > 0");
    }
    if (options.segments < 3) {
        return invalid(GeometryErrorCode::InvalidSegments,
                       "ConeOptions::segments must be >= 3");
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const float half_height = options.height * 0.5f;
    const float slope_length =
        std::sqrt(options.height * options.height +
                  options.radius * options.radius);

    positions.emplace_back(0.0f, half_height, 0.0f);
    normals.emplace_back(0.0f, 1.0f, 0.0f);
    texcoords.emplace_back(0.5f, 1.0f);

    for (uint32_t i = 0; i <= options.segments; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(options.segments);
        const float angle = 2.0f * kPi * u;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        positions.emplace_back(x * options.radius, -half_height,
                               z * options.radius);
        normals.emplace_back(x * options.height / slope_length,
                             options.radius / slope_length,
                             z * options.height / slope_length);
        texcoords.emplace_back(u, 0.0f);
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.segments * 3 +
                    (options.caps ? options.segments * 3 : 0));
    for (uint32_t i = 0; i < options.segments; ++i) {
        const uint32_t current = i + 1;
        const uint32_t next = i + 2;
        indices.push_back(0);
        indices.push_back(next);
        indices.push_back(current);
    }

    if (options.caps) {
        const uint32_t base_center =
            static_cast<uint32_t>(positions.size());
        positions.emplace_back(0.0f, -half_height, 0.0f);
        normals.emplace_back(0.0f, -1.0f, 0.0f);
        texcoords.emplace_back(0.5f, 0.5f);

        const uint32_t base_ring =
            static_cast<uint32_t>(positions.size());
        for (uint32_t i = 0; i < options.segments; ++i) {
            const float angle = 2.0f * kPi * static_cast<float>(i) /
                                static_cast<float>(options.segments);
            const float x = std::cos(angle);
            const float z = std::sin(angle);
            positions.emplace_back(x * options.radius, -half_height,
                                   z * options.radius);
            normals.emplace_back(0.0f, -1.0f, 0.0f);
            texcoords.emplace_back(0.5f + 0.5f * x, 0.5f + 0.5f * z);
        }

        for (uint32_t i = 0; i < options.segments; ++i) {
            const uint32_t next = (i + 1) % options.segments;
            indices.push_back(base_center);
            indices.push_back(base_ring + i);
            indices.push_back(base_ring + next);
        }
    }

    return buildMesh("makeCone", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

Expected<MeshData, GeometryError> makeTorus(const TorusOptions& options) {
    if (options.major_radius <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidMajorRadius,
                       "TorusOptions::major_radius must be > 0");
    }
    if (options.minor_radius <= 0.0f) {
        return invalid(GeometryErrorCode::InvalidMinorRadius,
                       "TorusOptions::minor_radius must be > 0");
    }
    if (options.minor_radius >= options.major_radius) {
        return invalid(GeometryErrorCode::InvalidMinorRadius,
                       "TorusOptions::minor_radius must be < major_radius");
    }
    if (options.major_segments < 3) {
        return invalid(GeometryErrorCode::InvalidMajorSegments,
                       "TorusOptions::major_segments must be >= 3");
    }
    if (options.minor_segments < 3) {
        return invalid(GeometryErrorCode::InvalidMinorSegments,
                       "TorusOptions::minor_segments must be >= 3");
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const uint32_t major_count = options.major_segments + 1;
    const uint32_t minor_count = options.minor_segments + 1;
    positions.reserve(major_count * minor_count);
    normals.reserve(major_count * minor_count);
    texcoords.reserve(major_count * minor_count);

    for (uint32_t major = 0; major < major_count; ++major) {
        const float u = static_cast<float>(major) /
                        static_cast<float>(options.major_segments);
        const float theta = 2.0f * kPi * u;
        const float cos_theta = std::cos(theta);
        const float sin_theta = std::sin(theta);
        for (uint32_t minor = 0; minor < minor_count; ++minor) {
            const float v = static_cast<float>(minor) /
                            static_cast<float>(options.minor_segments);
            const float phi = 2.0f * kPi * v;
            const float cos_phi = std::cos(phi);
            const float sin_phi = std::sin(phi);
            const float ring = options.major_radius +
                               options.minor_radius * cos_phi;
            positions.emplace_back(ring * cos_theta,
                                   options.minor_radius * sin_phi,
                                   ring * sin_theta);
            normals.emplace_back(cos_phi * cos_theta, sin_phi,
                                 cos_phi * sin_theta);
            texcoords.emplace_back(u, v);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(options.major_segments * options.minor_segments * 6);
    for (uint32_t major = 0; major < options.major_segments; ++major) {
        for (uint32_t minor = 0; minor < options.minor_segments; ++minor) {
            const uint32_t a = major * minor_count + minor;
            const uint32_t b = a + 1;
            const uint32_t c = a + minor_count;
            const uint32_t d = c + 1;
            const uint32_t quad[6] = {a, c, b, b, c, d};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    return buildMesh("makeTorus", positions, normals, texcoords,
                     std::move(indices), options.with_normals,
                     options.with_texcoords);
}

PrimitiveType primitiveType(const PrimitiveSpec& spec) {
    return std::visit(
        [](const auto& options) -> PrimitiveType {
            using Options = std::decay_t<decltype(options)>;
            if constexpr (std::is_same_v<Options, TriangleOptions>) {
                return PrimitiveType::Triangle;
            } else if constexpr (std::is_same_v<Options, QuadOptions>) {
                return PrimitiveType::Quad;
            } else if constexpr (std::is_same_v<Options, CubeOptions>) {
                return PrimitiveType::Cube;
            } else if constexpr (std::is_same_v<Options, PlaneOptions>) {
                return PrimitiveType::Plane;
            } else if constexpr (std::is_same_v<Options, CircleOptions>) {
                return PrimitiveType::Circle;
            } else if constexpr (std::is_same_v<Options, EllipseOptions>) {
                return PrimitiveType::Ellipse;
            } else if constexpr (std::is_same_v<Options, SphereOptions>) {
                return PrimitiveType::Sphere;
            } else if constexpr (std::is_same_v<Options, CylinderOptions>) {
                return PrimitiveType::Cylinder;
            } else if constexpr (std::is_same_v<Options, ConeOptions>) {
                return PrimitiveType::Cone;
            } else {
                return PrimitiveType::Torus;
            }
        },
        spec);
}

Expected<MeshData, GeometryError> makePrimitive(const PrimitiveSpec& spec) {
    return std::visit(
        [](const auto& options) -> Expected<MeshData, GeometryError> {
            using Options = std::decay_t<decltype(options)>;
            if constexpr (std::is_same_v<Options, TriangleOptions>) {
                return makeTriangle(options);
            } else if constexpr (std::is_same_v<Options, QuadOptions>) {
                return makeQuad(options);
            } else if constexpr (std::is_same_v<Options, CubeOptions>) {
                return makeCube(options);
            } else if constexpr (std::is_same_v<Options, PlaneOptions>) {
                return makePlane(options);
            } else if constexpr (std::is_same_v<Options, CircleOptions>) {
                return makeCircle(options);
            } else if constexpr (std::is_same_v<Options, EllipseOptions>) {
                return makeEllipse(options);
            } else if constexpr (std::is_same_v<Options, SphereOptions>) {
                return makeSphere(options);
            } else if constexpr (std::is_same_v<Options, CylinderOptions>) {
                return makeCylinder(options);
            } else if constexpr (std::is_same_v<Options, ConeOptions>) {
                return makeCone(options);
            } else {
                return makeTorus(options);
            }
        },
        spec);
}

}  // namespace loom::geometry
