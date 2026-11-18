#include <loom_ext/world/World.h>

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

namespace loom::world {
namespace {

constexpr double kPi = 3.14159265358979323846;

struct FaceBasis {
    glm::dvec3 normal;
    glm::dvec3 u;
    glm::dvec3 v;
};

FaceBasis faceBasis(CubeFace face) {
    switch (face) {
        case CubeFace::PositiveX:
            return {{1.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, {0.0, 1.0, 0.0}};
        case CubeFace::NegativeX:
            return {{-1.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, {0.0, 1.0, 0.0}};
        case CubeFace::PositiveY:
            return {{0.0, 1.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, -1.0}};
        case CubeFace::NegativeY:
            return {{0.0, -1.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0}};
        case CubeFace::PositiveZ:
            return {{0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
        case CubeFace::NegativeZ:
            return {{0.0, 0.0, -1.0}, {-1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
    }
    return {{0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
}

double evaluateHeight(const SphereHeightFunction& height,
                      const glm::dvec3& direction) {
    return height ? height(direction) : 0.0;
}

glm::vec3 surfacePosition(CubeFace face, double u, double v, double radius,
                          double height_scale,
                          const glm::dvec3& render_origin,
                          const SphereHeightFunction& height) {
    const glm::dvec3 direction = cubeSphereDirection(face, u, v);
    const double displacement =
        evaluateHeight(height, direction) * height_scale;
    const glm::dvec3 world = direction * (radius + displacement);
    return glm::vec3(world - render_origin);
}

glm::vec3 surfaceNormal(CubeFace face, double u, double v, double radius,
                        double height_scale, const glm::dvec3& render_origin,
                        const SphereHeightFunction& height) {
    constexpr double kEpsilon = 1e-3;
    const double u0 = std::max(0.0, u - kEpsilon);
    const double u1 = std::min(1.0, u + kEpsilon);
    const double v0 = std::max(0.0, v - kEpsilon);
    const double v1 = std::min(1.0, v + kEpsilon);
    const glm::vec3 du =
        surfacePosition(face, u1, v, radius, height_scale, render_origin,
                        height) -
        surfacePosition(face, u0, v, radius, height_scale, render_origin,
                        height);
    const glm::vec3 dv =
        surfacePosition(face, u, v1, radius, height_scale, render_origin,
                        height) -
        surfacePosition(face, u, v0, radius, height_scale, render_origin,
                        height);
    glm::vec3 normal = glm::cross(du, dv);
    if (glm::dot(normal, normal) < 1e-12f) {
        return glm::vec3(cubeSphereDirection(face, u, v));
    }
    normal = glm::normalize(normal);
    const glm::vec3 outward = glm::vec3(cubeSphereDirection(face, u, v));
    if (glm::dot(normal, outward) < 0.0f) {
        normal = -normal;
    }
    return normal;
}

void appendFace(CubeFace face, uint32_t segments, double radius,
                double height_scale, double skirt_depth,
                const glm::dvec3& render_origin,
                const SphereHeightFunction& height,
                std::vector<glm::vec3>& positions,
                std::vector<glm::vec3>& normals,
                std::vector<glm::vec2>& texcoords,
                std::vector<uint32_t>& indices) {
    if (segments == 0) {
        return;
    }
    const uint32_t cols = segments + 1;
    const auto base = static_cast<uint32_t>(positions.size());
    positions.reserve(positions.size() +
                      static_cast<size_t>(cols) * cols);
    normals.reserve(positions.capacity());
    texcoords.reserve(positions.capacity());

    for (uint32_t y = 0; y <= segments; ++y) {
        const double v = static_cast<double>(y) / segments;
        for (uint32_t x = 0; x <= segments; ++x) {
            const double u = static_cast<double>(x) / segments;
            positions.push_back(surfacePosition(face, u, v, radius,
                                                height_scale, render_origin,
                                                height));
            normals.push_back(surfaceNormal(face, u, v, radius, height_scale,
                                            render_origin, height));
            texcoords.push_back(
                cubeSphereTexcoord(cubeSphereDirection(face, u, v)));
        }
    }

    for (uint32_t y = 0; y < segments; ++y) {
        for (uint32_t x = 0; x < segments; ++x) {
            const uint32_t a = base + y * cols + x;
            const uint32_t b = a + 1;
            const uint32_t c = b + cols;
            const uint32_t d = a + cols;
            const uint32_t quad[6] = {a, b, c, a, c, d};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    if (skirt_depth <= 0.0) {
        return;
    }
    const auto addSkirt = [&](const std::vector<uint32_t>& edge) {
        std::vector<uint32_t> bottom;
        bottom.reserve(edge.size());
        for (uint32_t top : edge) {
            glm::vec3 point = positions[top];
            point -= normals[top] * static_cast<float>(skirt_depth);
            positions.push_back(point);
            normals.push_back(normals[top]);
            texcoords.push_back(texcoords[top]);
            bottom.push_back(static_cast<uint32_t>(positions.size() - 1));
        }
        for (size_t i = 0; i + 1 < edge.size(); ++i) {
            const uint32_t a = edge[i];
            const uint32_t b = edge[i + 1];
            const uint32_t c = bottom[i + 1];
            const uint32_t d = bottom[i];
            const uint32_t quad[6] = {a, b, c, a, c, d};
            indices.insert(indices.end(), quad, quad + 6);
        }
    };
    std::vector<uint32_t> edge;
    edge.reserve(cols);
    for (uint32_t x = 0; x <= segments; ++x) {
        edge.push_back(base + x);
    }
    addSkirt(edge);
    edge.clear();
    for (uint32_t x = 0; x <= segments; ++x) {
        edge.push_back(base + segments * cols + x);
    }
    addSkirt(edge);
    edge.clear();
    for (uint32_t y = 0; y <= segments; ++y) {
        edge.push_back(base + y * cols);
    }
    addSkirt(edge);
    edge.clear();
    for (uint32_t y = 0; y <= segments; ++y) {
        edge.push_back(base + y * cols + segments);
    }
    addSkirt(edge);
}

MeshData makeMesh(std::vector<glm::vec3> positions,
                  std::vector<glm::vec3> normals,
                  std::vector<glm::vec2> texcoords,
                  std::vector<uint32_t> indices) {
    MeshData mesh = mesh_data::fromPositionsNormalsTexcoords(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals),
        std::span<const glm::vec2>(texcoords));
    mesh.indices = std::move(indices);
    return mesh;
}

}  // namespace

bool HeightField::valid() const noexcept {
    return width > 0 && depth > 0 &&
           heights.size() == static_cast<size_t>(width) * depth;
}

double HeightField::heightAt(double x, double z) const noexcept {
    if (!valid()) {
        return origin.y;
    }
    const double local_x = (x - origin.x) / spacing;
    const double local_z = (z - origin.z) / spacing;
    const double clamped_x =
        std::clamp(local_x, 0.0, static_cast<double>(width - 1));
    const double clamped_z =
        std::clamp(local_z, 0.0, static_cast<double>(depth - 1));
    const auto x0 = static_cast<uint32_t>(clamped_x);
    const auto z0 = static_cast<uint32_t>(clamped_z);
    const auto x1 = std::min(x0 + 1, width - 1);
    const auto z1 = std::min(z0 + 1, depth - 1);
    const double tx = clamped_x - static_cast<double>(x0);
    const double tz = clamped_z - static_cast<double>(z0);
    const auto at = [&](uint32_t px, uint32_t pz) {
        return heights[static_cast<size_t>(pz) * width + px];
    };
    return (at(x0, z0) * (1.0 - tx) + at(x1, z0) * tx) * (1.0 - tz) +
           (at(x0, z1) * (1.0 - tx) + at(x1, z1) * tx) * tz + origin.y;
}

glm::dvec3 HeightField::normalAt(double x, double z) const noexcept {
    if (!valid()) {
        return glm::dvec3(0.0, 1.0, 0.0);
    }
    const double dx = (heightAt(x + spacing, z) - heightAt(x - spacing, z)) /
                      (2.0 * spacing);
    const double dz = (heightAt(x, z + spacing) - heightAt(x, z - spacing)) /
                      (2.0 * spacing);
    return glm::normalize(glm::dvec3(-dx, 1.0, -dz));
}

MeshData buildTerrainChunk(const HeightField& field,
                           const TerrainChunkDesc& desc,
                           const glm::dvec3& render_origin) {
    if (!field.valid() || desc.segments_x == 0 || desc.segments_z == 0 ||
        desc.start_x + desc.segments_x >= field.width ||
        desc.start_z + desc.segments_z >= field.depth) {
        return {};
    }

    const uint32_t cols = desc.segments_x + 1;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    positions.reserve(static_cast<size_t>(cols) * (desc.segments_z + 1));
    normals.reserve(positions.capacity());
    texcoords.reserve(positions.capacity());

    const double uv_width =
        static_cast<double>(field.width - 1) * field.spacing;
    const double uv_depth =
        static_cast<double>(field.depth - 1) * field.spacing;

    for (uint32_t z = 0; z <= desc.segments_z; ++z) {
        for (uint32_t x = 0; x <= desc.segments_x; ++x) {
            const uint32_t sx = desc.start_x + x;
            const uint32_t sz = desc.start_z + z;
            const double wx =
                field.origin.x + static_cast<double>(sx) * field.spacing;
            const double wz =
                field.origin.z + static_cast<double>(sz) * field.spacing;
            const double wy = field.heightAt(wx, wz);
            positions.emplace_back(
                static_cast<float>(wx - render_origin.x),
                static_cast<float>(wy - render_origin.y),
                static_cast<float>(wz - render_origin.z));
            normals.push_back(glm::vec3(field.normalAt(wx, wz)));
            texcoords.emplace_back(
                static_cast<float>((wx - field.origin.x) / uv_width),
                static_cast<float>((wz - field.origin.z) / uv_depth));
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(static_cast<size_t>(desc.segments_x) *
                    desc.segments_z * 6);
    for (uint32_t z = 0; z < desc.segments_z; ++z) {
        for (uint32_t x = 0; x < desc.segments_x; ++x) {
            const uint32_t a = z * cols + x;
            const uint32_t b = a + 1;
            const uint32_t d = a + cols;
            const uint32_t c = d + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    if (desc.skirt_depth > 0.0) {
        const auto add_skirt = [&](const std::vector<uint32_t>& edge) {
            std::vector<uint32_t> bottom;
            bottom.reserve(edge.size());
            for (uint32_t top : edge) {
                glm::vec3 p = positions[top];
                p.y -= static_cast<float>(desc.skirt_depth);
                positions.push_back(p);
                normals.push_back(normals[top]);
                texcoords.push_back(texcoords[top]);
                bottom.push_back(static_cast<uint32_t>(positions.size() - 1));
            }
            for (size_t i = 0; i + 1 < edge.size(); ++i) {
                const uint32_t a = edge[i];
                const uint32_t b = edge[i + 1];
                const uint32_t c = bottom[i + 1];
                const uint32_t d = bottom[i];
                const uint32_t quad[6] = {a, b, c, a, c, d};
                indices.insert(indices.end(), quad, quad + 6);
            }
        };
        std::vector<uint32_t> edge;
        edge.reserve(desc.segments_x + 1);
        for (uint32_t x = 0; x <= desc.segments_x; ++x) {
            edge.push_back(x);
        }
        add_skirt(edge);
        edge.clear();
        for (uint32_t x = 0; x <= desc.segments_x; ++x) {
            edge.push_back(static_cast<uint32_t>(desc.segments_z) * cols + x);
        }
        add_skirt(edge);
        edge.clear();
        for (uint32_t z = 0; z <= desc.segments_z; ++z) {
            edge.push_back(z * cols);
        }
        add_skirt(edge);
        edge.clear();
        for (uint32_t z = 0; z <= desc.segments_z; ++z) {
            edge.push_back(z * cols + desc.segments_x);
        }
        add_skirt(edge);
    }

    MeshData mesh = mesh_data::fromPositionsNormalsTexcoords(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals),
        std::span<const glm::vec2>(texcoords));
    mesh.indices = std::move(indices);
    return mesh;
}

glm::dvec3 cubeSphereDirection(CubeFace face, double u, double v) {
    const FaceBasis basis = faceBasis(face);
    const glm::dvec3 point = basis.normal + basis.u * (2.0 * u - 1.0) +
                             basis.v * (2.0 * v - 1.0);
    return glm::normalize(point);
}

glm::dvec2 cubeSphereTexcoord(const glm::dvec3& direction) {
    const glm::dvec3 dir = glm::normalize(direction);
    double u = std::atan2(dir.z, dir.x) / (2.0 * kPi);
    if (u < 0.0) {
        u += 1.0;
    }
    const double v =
        0.5 + std::asin(std::clamp(dir.y, -1.0, 1.0)) / kPi;
    return glm::dvec2(static_cast<float>(u), static_cast<float>(v));
}

MeshData buildCubeSphereChunk(const CubeSphereChunkDesc& desc,
                              const SphereHeightFunction& height) {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    std::vector<uint32_t> indices;
    appendFace(desc.face, desc.segments, desc.radius, desc.height_scale,
               desc.skirt_depth, desc.render_origin, height, positions,
               normals, texcoords, indices);
    return makeMesh(std::move(positions), std::move(normals),
                    std::move(texcoords), std::move(indices));
}

MeshData buildCubeSphere(const CubeSphereDesc& desc,
                         const SphereHeightFunction& height) {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    std::vector<uint32_t> indices;
    for (int face = 0; face < 6; ++face) {
        appendFace(static_cast<CubeFace>(face), desc.segments, desc.radius,
                   desc.height_scale, 0.0, desc.render_origin, height,
                   positions, normals, texcoords, indices);
    }
    return makeMesh(std::move(positions), std::move(normals),
                    std::move(texcoords), std::move(indices));
}

MeshData buildCubeSpherePatchMesh(
    const CubeSpherePatchMeshDesc& desc,
    const SphereHeightFunction& height) {
    if (desc.divisions == 0) {
        return {};
    }
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const uint32_t patches = desc.divisions * desc.divisions;
    positions.reserve(static_cast<size_t>(patches) * 4);
    normals.reserve(positions.capacity());
    texcoords.reserve(positions.capacity());

    for (uint32_t y = 0; y < desc.divisions; ++y) {
        for (uint32_t x = 0; x < desc.divisions; ++x) {
            const double u0 = static_cast<double>(x) / desc.divisions;
            const double u1 = static_cast<double>(x + 1) / desc.divisions;
            const double v0 = static_cast<double>(y) / desc.divisions;
            const double v1 = static_cast<double>(y + 1) / desc.divisions;
            const glm::dvec2 corners[4] = {{u0, v0}, {u1, v0}, {u1, v1},
                                           {u0, v1}};
            for (const glm::dvec2& corner : corners) {
                positions.push_back(surfacePosition(
                    desc.face, corner.x, corner.y, desc.radius,
                    desc.height_scale, desc.render_origin, height));
                normals.push_back(surfaceNormal(
                    desc.face, corner.x, corner.y, desc.radius,
                    desc.height_scale, desc.render_origin, height));
                texcoords.push_back(cubeSphereTexcoord(
                    cubeSphereDirection(desc.face, corner.x, corner.y)));
            }
        }
    }
    return makeMesh(std::move(positions), std::move(normals),
                    std::move(texcoords), {});
}

void World::setHeightField(HeightField field) {
    height_field_ = std::move(field);
}

const HeightField& World::heightField() const noexcept {
    return height_field_;
}

scene::Scene& World::scene() noexcept { return scene_; }

const scene::Scene& World::scene() const noexcept { return scene_; }

void World::extractRenderItems(std::vector<RenderItem>& out,
                               const glm::dvec3& origin) const {
    scene_.extractRenderItems(out, origin);
}

}  // namespace loom::world
