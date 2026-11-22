#include <loom_ext/geometry/Primitives.h>

#include <cmath>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace loom::geometry {

MeshData triangle() {
    const glm::vec3 positions[3] = {
        {0.0f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    return mesh_data::fromPositions(std::span<const glm::vec3>(positions, 3));
}

MeshData cube() {
    const glm::vec3 positions[24] = {
        {-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        {0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, -0.5f},
        {0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, 0.5f},
        {-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, -0.5f},
        {-0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f},
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, 0.5f},
    };

    const glm::vec3 normals[24] = {
        {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f},
        {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
        {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f},
    };

    std::vector<uint32_t> indices;
    indices.reserve(36);
    for (uint32_t face = 0; face < 6; ++face) {
        const uint32_t base = face * 4;
        const uint32_t face_indices[6] = {
            base, base + 1, base + 2, base, base + 2, base + 3};
        indices.insert(indices.end(), face_indices, face_indices + 6);
    }

    MeshData result = mesh_data::fromPositionsNormals(
        std::span<const glm::vec3>(positions, 24),
        std::span<const glm::vec3>(normals, 24));
    result.indices = std::move(indices);

    if (!result.validate()) {
        return {};
    }
    return result;
}


namespace {

MeshData makeIndexed(std::vector<glm::vec3> positions,
                     std::vector<glm::vec3> normals,
                     std::vector<glm::vec2> texcoords,
                     std::vector<uint32_t> indices, bool with_normals,
                     bool with_texcoords) {
    MeshData result;
    if (with_normals && with_texcoords) {
        result = mesh_data::fromPositionsNormalsTexcoords(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec3>(normals),
            std::span<const glm::vec2>(texcoords));
    } else if (with_normals) {
        result = mesh_data::fromPositionsNormals(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec3>(normals));
    } else if (with_texcoords) {
        result = mesh_data::fromPositionsTexcoords(
            std::span<const glm::vec3>(positions),
            std::span<const glm::vec2>(texcoords));
    } else {
        result = mesh_data::fromPositions(
            std::span<const glm::vec3>(positions));
    }
    result.indices = std::move(indices);
    if (!result.validate()) {
        return {};
    }
    return result;
}

constexpr float kPi = 3.14159265359f;

}  // namespace

MeshData makeCube(const CubeOptions& options) {
    if (options.size <= 0.0f) {
        return {};
    }

    const float h = options.size * 0.5f;
    const glm::vec3 positions[24] = {
        {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h},
        {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h},
        {h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h},
        {-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h},
        {-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h},
        {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h},
    };
    const glm::vec3 normals[24] = {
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
    const glm::vec2 texcoords[24] = {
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

    MeshData result;
    if (options.with_texcoords) {
        result = mesh_data::fromPositionsNormalsTexcoords(
            std::span<const glm::vec3>(positions, 24),
            std::span<const glm::vec3>(normals, 24),
            std::span<const glm::vec2>(texcoords, 24));
    } else {
        result = mesh_data::fromPositionsNormals(
            std::span<const glm::vec3>(positions, 24),
            std::span<const glm::vec3>(normals, 24));
    }
    result.indices = std::move(indices);
    if (!result.validate()) {
        return {};
    }
    return result;
}

MeshData makePlane(const PlaneOptions& options) {
    if (options.width <= 0.0f || options.depth <= 0.0f ||
        options.segments_x == 0 || options.segments_z == 0) {
        return {};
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
            positions.emplace_back(
                (u - 0.5f) * options.width, 0.0f,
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
    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices),
                       options.with_normals, options.with_texcoords);
}

MeshData makeQuad(const QuadOptions& options) {
    return makePlane(options);
}

MeshData makeCircle(const CircleOptions& options) {
    if (options.radius <= 0.0f || options.segments < 3) {
        return {};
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
    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices), true,
                       true);
}

MeshData makeEllipse(const EllipseOptions& options) {
    if (options.radius_x <= 0.0f || options.radius_z <= 0.0f ||
        options.segments < 3) {
        return {};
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
    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices), true, true);
}

MeshData makeSphere(const SphereOptions& options) {
    if (options.radius <= 0.0f || options.segments < 3 ||
        options.rings < 2) {
        return {};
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
    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices), true,
                       options.with_texcoords);
}

MeshData makeCylinder(const CylinderOptions& options) {
    if (options.radius <= 0.0f || options.height <= 0.0f ||
        options.segments < 3) {
        return {};
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const float half_height = options.height * 0.5f;
    const uint32_t side_cols = options.segments + 1;
    positions.reserve(side_cols * 2 + (options.caps ? options.segments * 2 + 2 : 0));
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

    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices), true,
                       options.with_texcoords);
}

MeshData makeCone(const ConeOptions& options) {
    if (options.radius <= 0.0f || options.height <= 0.0f ||
        options.segments < 3) {
        return {};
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

    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices), true,
                       options.with_texcoords);
}

MeshData makeTorus(const TorusOptions& options) {
    if (options.major_radius <= 0.0f || options.minor_radius <= 0.0f ||
        options.major_segments < 3 || options.minor_segments < 3) {
        return {};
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

    return makeIndexed(std::move(positions), std::move(normals),
                       std::move(texcoords), std::move(indices), true,
                       options.with_texcoords);
}


namespace {

Expected<MeshData, Error> checkedMesh(MeshData data, const char* name) {
    if (data.layout.attributes.empty() || data.vertex_data.empty()) {
        return Error{Error::Code::InvalidMeshLayout,
                     std::string(name) + " produced an empty mesh"};
    }
    return data;
}

}  // namespace

Expected<MeshData, Error> tryMakeCube(const CubeOptions& options) {
    return checkedMesh(makeCube(options), "makeCube");
}

Expected<MeshData, Error> tryMakePlane(const PlaneOptions& options) {
    return checkedMesh(makePlane(options), "makePlane");
}

Expected<MeshData, Error> tryMakeQuad(const QuadOptions& options) {
    return checkedMesh(makeQuad(options), "makeQuad");
}

Expected<MeshData, Error> tryMakeCircle(const CircleOptions& options) {
    return checkedMesh(makeCircle(options), "makeCircle");
}

Expected<MeshData, Error> tryMakeEllipse(const EllipseOptions& options) {
    return checkedMesh(makeEllipse(options), "makeEllipse");
}

Expected<MeshData, Error> tryMakeSphere(const SphereOptions& options) {
    return checkedMesh(makeSphere(options), "makeSphere");
}

Expected<MeshData, Error> tryMakeCylinder(const CylinderOptions& options) {
    return checkedMesh(makeCylinder(options), "makeCylinder");
}

Expected<MeshData, Error> tryMakeCone(const ConeOptions& options) {
    return checkedMesh(makeCone(options), "makeCone");
}

Expected<MeshData, Error> tryMakeTorus(const TorusOptions& options) {
    return checkedMesh(makeTorus(options), "makeTorus");
}

Expected<MeshData, Error> tryMakePrimitive(PrimitiveType type) {
    PrimitiveOptions options;
    options.type = type;
    return tryMakePrimitive(options);
}

Expected<MeshData, Error> tryMakePrimitive(const PrimitiveOptions& options) {
    switch (options.type) {
        case PrimitiveType::Triangle:
            return checkedMesh(triangle(), "triangle");
        case PrimitiveType::Cube:
            return tryMakeCube(CubeOptions{1.0f, options.with_texcoords});
        case PrimitiveType::Quad:
            return tryMakeQuad(PlaneOptions{
                options.width, options.depth, 1, 1, options.with_normals,
                options.with_texcoords});
        case PrimitiveType::Plane: {
            PlaneOptions plane;
            plane.width = options.width;
            plane.depth = options.depth;
            plane.segments_x = options.segments_x;
            plane.segments_z = options.segments_z;
            plane.with_normals = options.with_normals;
            plane.with_texcoords = options.with_texcoords;
            return tryMakePlane(plane);
        }
        case PrimitiveType::Circle: {
            CircleOptions circle;
            circle.radius = options.radius;
            circle.segments = options.segments;
            return tryMakeCircle(circle);
        }
        case PrimitiveType::Ellipse: {
            EllipseOptions ellipse;
            ellipse.radius_x = options.radius_x;
            ellipse.radius_z = options.radius_z;
            ellipse.segments = options.segments;
            return tryMakeEllipse(ellipse);
        }
        case PrimitiveType::Sphere: {
            SphereOptions sphere;
            sphere.radius = options.radius;
            sphere.segments = options.segments;
            sphere.rings = options.rings;
            sphere.with_texcoords = options.with_texcoords;
            return tryMakeSphere(sphere);
        }
        case PrimitiveType::Cylinder: {
            CylinderOptions cylinder;
            cylinder.radius = options.radius;
            cylinder.height = options.height;
            cylinder.segments = options.segments;
            cylinder.caps = options.caps;
            cylinder.with_texcoords = options.with_texcoords;
            return tryMakeCylinder(cylinder);
        }
        case PrimitiveType::Cone: {
            ConeOptions cone;
            cone.radius = options.radius;
            cone.height = options.height;
            cone.segments = options.segments;
            cone.caps = options.caps;
            cone.with_texcoords = options.with_texcoords;
            return tryMakeCone(cone);
        }
        case PrimitiveType::Torus: {
            TorusOptions torus;
            torus.major_radius = options.major_radius;
            torus.minor_radius = options.minor_radius;
            torus.major_segments = options.major_segments;
            torus.minor_segments = options.minor_segments;
            torus.with_texcoords = options.with_texcoords;
            return tryMakeTorus(torus);
        }
    }
    return Error{Error::Code::InvalidMeshLayout, "unknown primitive type"};
}

MeshData makePrimitive(PrimitiveType type) {
    PrimitiveOptions options;
    options.type = type;
    return makePrimitive(options);
}

MeshData makePrimitive(const PrimitiveOptions& options) {
    switch (options.type) {
        case PrimitiveType::Triangle:
            return triangle();
        case PrimitiveType::Cube:
            return makeCube(
                CubeOptions{1.0f, options.with_texcoords});
        case PrimitiveType::Quad:
            return makeQuad(PlaneOptions{
                options.width, options.depth, 1, 1, options.with_normals,
                options.with_texcoords});
        case PrimitiveType::Plane: {
            PlaneOptions plane;
            plane.width = options.width;
            plane.depth = options.depth;
            plane.segments_x = options.segments_x;
            plane.segments_z = options.segments_z;
            plane.with_normals = options.with_normals;
            plane.with_texcoords = options.with_texcoords;
            return makePlane(plane);
        }
        case PrimitiveType::Circle: {
            CircleOptions circle;
            circle.radius = options.radius;
            circle.segments = options.segments;
            return makeCircle(circle);
        }
        case PrimitiveType::Ellipse: {
            EllipseOptions ellipse;
            ellipse.radius_x = options.radius_x;
            ellipse.radius_z = options.radius_z;
            ellipse.segments = options.segments;
            return makeEllipse(ellipse);
        }
        case PrimitiveType::Sphere: {
            SphereOptions sphere;
            sphere.radius = options.radius;
            sphere.segments = options.segments;
            sphere.rings = options.rings;
            sphere.with_texcoords = options.with_texcoords;
            return makeSphere(sphere);
        }
        case PrimitiveType::Cylinder: {
            CylinderOptions cylinder;
            cylinder.radius = options.radius;
            cylinder.height = options.height;
            cylinder.segments = options.segments;
            cylinder.caps = options.caps;
            cylinder.with_texcoords = options.with_texcoords;
            return makeCylinder(cylinder);
        }
        case PrimitiveType::Cone: {
            ConeOptions cone;
            cone.radius = options.radius;
            cone.height = options.height;
            cone.segments = options.segments;
            cone.caps = options.caps;
            cone.with_texcoords = options.with_texcoords;
            return makeCone(cone);
        }
        case PrimitiveType::Torus: {
            TorusOptions torus;
            torus.major_radius = options.major_radius;
            torus.minor_radius = options.minor_radius;
            torus.major_segments = options.major_segments;
            torus.minor_segments = options.minor_segments;
            torus.with_texcoords = options.with_texcoords;
            return makeTorus(torus);
        }
    }
    return {};
}

}  // namespace loom::geometry
