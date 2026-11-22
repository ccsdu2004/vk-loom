#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

enum class Mode { Spheres, Terrain };

struct LodLevel {
    loom::MeshOwner mesh;
};

struct LodObject {
    glm::vec3           position;
    float               scale;
    size_t              selected = 0;
    loom::MaterialOwner material;
};

constexpr int   kChunkCount = 4;
constexpr float kChunkSize = 16.0f;
constexpr float kTerrainSize = kChunkCount * kChunkSize;

float terrainHeight(float x, float z) {
    return 1.6f * std::sin(x * 0.18f) * std::cos(z * 0.15f) +
           0.8f * std::sin(x * 0.35f + z * 0.22f) +
           0.35f * std::cos(x * 0.70f - z * 0.50f) +
           0.12f * std::sin(x * 1.40f + z * 1.10f);
}

glm::vec3 terrainNormal(float x, float z) {
    constexpr float kEpsilon = 0.25f;
    const float left = terrainHeight(x - kEpsilon, z);
    const float right = terrainHeight(x + kEpsilon, z);
    const float down = terrainHeight(x, z - kEpsilon);
    const float up = terrainHeight(x, z + kEpsilon);
    return glm::normalize(
        glm::vec3(left - right, 2.0f * kEpsilon, down - up));
}

loom::MeshData buildChunk(float origin_x, float origin_z,
                          uint32_t segments) {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texcoords;
    const uint32_t cols = segments + 1;
    positions.reserve(cols * cols);
    normals.reserve(cols * cols);
    texcoords.reserve(cols * cols);

    for (uint32_t z = 0; z <= segments; ++z) {
        const float v = static_cast<float>(z) /
                        static_cast<float>(segments);
        for (uint32_t x = 0; x <= segments; ++x) {
            const float u = static_cast<float>(x) /
                            static_cast<float>(segments);
            const float world_x = origin_x + u * kChunkSize;
            const float world_z = origin_z + v * kChunkSize;
            positions.emplace_back(world_x, terrainHeight(world_x, world_z),
                                   world_z);
            normals.push_back(terrainNormal(world_x, world_z));
            texcoords.emplace_back(
                (world_x + kTerrainSize * 0.5f) / kTerrainSize,
                (world_z + kTerrainSize * 0.5f) / kTerrainSize);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(segments * segments * 6 + segments * 4 * 6);
    for (uint32_t z = 0; z < segments; ++z) {
        for (uint32_t x = 0; x < segments; ++x) {
            const uint32_t a = z * cols + x;
            const uint32_t b = a + 1;
            const uint32_t d = a + cols;
            const uint32_t c = d + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    const auto add_skirt = [&](const std::vector<uint32_t>& edge) {
        std::vector<uint32_t> bottom;
        bottom.reserve(edge.size());
        for (uint32_t top : edge) {
            positions.push_back(positions[top] - glm::vec3(0.0f, 4.0f, 0.0f));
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
    edge.reserve(segments + 1);
    for (uint32_t x = 0; x <= segments; ++x) {
        edge.push_back(x);
    }
    add_skirt(edge);
    edge.clear();
    for (uint32_t x = 0; x <= segments; ++x) {
        edge.push_back(segments * cols + x);
    }
    add_skirt(edge);
    edge.clear();
    for (uint32_t z = 0; z <= segments; ++z) {
        edge.push_back(z * cols);
    }
    add_skirt(edge);
    edge.clear();
    for (uint32_t z = 0; z <= segments; ++z) {
        edge.push_back(z * cols + segments);
    }
    add_skirt(edge);

    loom::MeshData mesh = loom::mesh_data::fromPositionsNormalsTexcoords(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals),
        std::span<const glm::vec2>(texcoords));
    mesh.indices = std::move(indices);
    return mesh;
}

struct Chunk {
    glm::vec3                      center{0.0f};
    std::array<loom::MeshOwner, 3> lod;
    uint32_t                       selected = 0;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string mode_name = "spheres";
    std::string texture_override;
    CLI::App app{"Loom merged LOD demo (mesh_lod + terrain)"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name,
                   "Initial scene: spheres or terrain")
        ->check(CLI::IsMember({"spheres", "terrain"}));
    app.add_option("--texture", texture_override,
                   "Texture override used by both scenes");
    CLI11_PARSE(app, argc, argv);

    Mode mode = mode_name == "terrain" ? Mode::Terrain : Mode::Spheres;

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: LOD Demo",
        .width = 1280,
        .height = 720,
        .resizable = true,
    });
    if (!window_result) {
        std::fprintf(stderr, "Window::create failed: %s\n",
                     window_result.error().message.c_str());
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result =
        loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::create failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    const std::string sphere_texture_path =
        texture_override.empty()
            ? std::string(LOOM_DATA_DIR) + "/images/abstract-003.png"
            : texture_override;
    const std::string terrain_texture_path =
        texture_override.empty()
            ? std::string(LOOM_DATA_DIR) + "/images/forest.png"
            : texture_override;

    const auto load_texture = [&](const std::string& path,
                                  loom::TextureOwner& out) {
        auto texture_result = loom::importTexture(path);
        if (!texture_result) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         texture_result.error().message.c_str());
            return false;
        }
        auto texture = renderer.createTexture(
            texture_result->desc, texture_result->pixels);
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return false;
        }
        out = std::move(*texture);
        return true;
    };

    loom::TextureOwner sphere_texture;
    loom::TextureOwner terrain_texture;
    if (!load_texture(sphere_texture_path, sphere_texture)) {
        return 1;
    }
    if (!load_texture(terrain_texture_path, terrain_texture)) {
        return 1;
    }

    loom::SamplerDesc albedo_sampler;
    albedo_sampler.min_filter = loom::FilterMode::Linear;
    albedo_sampler.mag_filter = loom::FilterMode::Linear;
    albedo_sampler.address_u = loom::AddressMode::Repeat;
    albedo_sampler.address_v = loom::AddressMode::Repeat;

    loom::SamplerDesc detail_sampler = albedo_sampler;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        150.0f);
    camera.lookAt(glm::vec3(0.0f, 4.5f, 14.0f), glm::vec3(0.0f, 0.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    const std::array<glm::vec4, 3> lod_colors = {
        glm::vec4(0.30f, 0.82f, 0.38f, 1.0f),
        glm::vec4(0.95f, 0.62f, 0.20f, 1.0f),
        glm::vec4(0.92f, 0.26f, 0.22f, 1.0f),
    };
    const std::array<std::array<uint32_t, 2>, 3> lod_resolution = {{
        {48, 24}, {24, 12}, {12, 6}}};

    const auto create_lod_material = [&](glm::vec4 color, float uv_scale) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_LOD_DEMO_SHADER_DIR) + "/lod.vert.spv",
            .fragment_shader =
                std::string(LOOM_LOD_DEMO_SHADER_DIR) + "/lod.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, albedo_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const glm::vec4 uv_scale_value(uv_scale, 0.0f, 0.0f, 0.0f);
        const std::span<const glm::vec4> tint(&color, 1);
        const std::span<const glm::vec4> uv_span(&uv_scale_value, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint));
        (void)material->get()->setUniform(4, std::as_bytes(uv_span));
        (void)material->get()->setTexture(0, sphere_texture.view());
        return std::move(*material);
    };

    std::array<LodLevel, 3> levels;
    for (size_t i = 0; i < levels.size(); ++i) {
        loom::geometry::PrimitiveOptions sphere;
        sphere.type = loom::geometry::PrimitiveType::Sphere;
        sphere.radius = 0.75f;
        sphere.segments = lod_resolution[i][0];
        sphere.rings = lod_resolution[i][1];
        auto mesh = renderer.createMesh(
            loom::geometry::makePrimitive(sphere));
        if (!mesh) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh.error().message.c_str());
            return 1;
        }
        levels[i].mesh = std::move(*mesh);
    }

    loom::geometry::PrimitiveOptions ground;
    ground.type = loom::geometry::PrimitiveType::Plane;
    ground.width = 24.0f;
    ground.depth = 24.0f;
    auto ground_result = renderer.createMesh(
        loom::geometry::makePrimitive(ground));
    if (!ground_result) {
        std::fprintf(stderr, "createMesh (ground) failed: %s\n",
                     ground_result.error().message.c_str());
        return 1;
    }
    auto ground_mesh = std::move(*ground_result);
    loom::MaterialOwner ground_material =
        create_lod_material(glm::vec4(0.35f, 0.40f, 0.36f, 1.0f), 10.0f);
    if (!ground_material) {
        return 1;
    }

    std::vector<LodObject> objects;
    for (int z = -2; z <= 2; ++z) {
        for (int x = -2; x <= 2; ++x) {
            LodObject object;
            object.position = glm::vec3(
                static_cast<float>(x) * 4.5f, 0.75f,
                static_cast<float>(z) * 4.5f);
            object.scale =
                1.0f + 0.12f * static_cast<float>((x + z + 4) % 3);
            object.material = create_lod_material(lod_colors[0], 1.0f);
            if (!object.material) {
                return 1;
            }
            objects.push_back(std::move(object));
        }
    }

    auto terrain_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_LOD_DEMO_SHADER_DIR) + "/terrain.vert.spv",
        .fragment_shader =
            std::string(LOOM_LOD_DEMO_SHADER_DIR) + "/terrain.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0, 1, detail_sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!terrain_material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     terrain_material_result.error().message.c_str());
        return 1;
    }
    auto terrain_material = std::move(*terrain_material_result);
    (void)terrain_material.get()->setTexture(0, terrain_texture.view());

    const std::array<uint32_t, 3> terrain_lod_segments = {16, 8, 4};
    std::vector<Chunk> chunks;
    chunks.reserve(kChunkCount * kChunkCount);
    for (int z = 0; z < kChunkCount; ++z) {
        for (int x = 0; x < kChunkCount; ++x) {
            Chunk chunk;
            const float origin_x =
                static_cast<float>(x) * kChunkSize - kTerrainSize * 0.5f;
            const float origin_z =
                static_cast<float>(z) * kChunkSize - kTerrainSize * 0.5f;
            const float center_x = origin_x + kChunkSize * 0.5f;
            const float center_z = origin_z + kChunkSize * 0.5f;
            chunk.center = glm::vec3(center_x,
                                     terrainHeight(center_x, center_z),
                                     center_z);
            for (size_t lod = 0; lod < terrain_lod_segments.size(); ++lod) {
                auto mesh = renderer.createMesh(
                    buildChunk(origin_x, origin_z, terrain_lod_segments[lod]));
                if (!mesh) {
                    std::fprintf(stderr, "createMesh failed: %s\n",
                                 mesh.error().message.c_str());
                    return 1;
                }
                chunk.lod[lod] = std::move(*mesh);
            }
            chunks.push_back(std::move(chunk));
        }
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "LOD Demo",
            "Keys 1/2: spheres/terrain; 3 LOD levels by camera distance",
            LOOM_LOD_DEMO_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    std::printf("mode: %s\n", mode == Mode::Terrain ? "terrain" : "spheres");

    renderer.graph().clear();
    renderer.graph().addPass("lod_demo", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw = [&](const loom::Mesh& mesh,
                                      loom::MaterialHandle mat) {
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(mat, mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };

                if (mode == Mode::Spheres) {
                    draw(*ground_mesh.get(), ground_material.view());
                    for (const LodObject& object : objects) {
                        draw(*levels[object.selected].mesh.get(),
                             object.material.view());
                    }
                } else {
                    for (const Chunk& chunk : chunks) {
                        const loom::Mesh& mesh =
                            *chunk.lod[chunk.selected].get();
                        draw(mesh, terrain_material.view());
                    }
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::Num1).pressed &&
                mode != Mode::Spheres) {
                mode = Mode::Spheres;
                std::printf("mode: spheres\n");
            }
            if (window.keyState(loom::Key::Num2).pressed &&
                mode != Mode::Terrain) {
                mode = Mode::Terrain;
                std::printf("mode: terrain\n");
            }

            const float time = context.frameParams().time_seconds;
            if (mode == Mode::Spheres) {
                const float orbit = 0.22f * std::sin(time * 0.16f);
                camera.setPerspective(
                    45.0f,
                    static_cast<float>(window.width()) / window.height(),
                    0.1f, 100.0f);
                camera.lookAt(
                    glm::vec3(std::sin(orbit) * 14.0f, 4.5f,
                              std::cos(orbit) * 14.0f),
                    glm::vec3(0.0f, 0.5f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));

                const glm::mat4 view_projection = camera.viewProjection();
                const std::span<const glm::mat4> vp_span(
                    &view_projection, 1);
                const glm::mat4 ground_world = glm::translate(
                    glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f));
                const std::span<const glm::mat4> ground_world_span(
                    &ground_world, 1);
                (void)ground_material.get()->setUniform(
                    1, std::as_bytes(ground_world_span));
                (void)ground_material.get()->setUniform(
                    2, std::as_bytes(vp_span));

                for (LodObject& object : objects) {
                    const float distance =
                        glm::length(camera.position() - object.position);
                    if (distance >= 22.0f) {
                        object.selected = 2;
                    } else if (distance >= 12.0f) {
                        object.selected = 1;
                    } else {
                        object.selected = 0;
                    }
                    glm::mat4 world = glm::translate(
                        glm::mat4(1.0f), object.position);
                    world = glm::scale(world, glm::vec3(object.scale));
                    const std::span<const glm::mat4> world_span(&world, 1);
                    const std::span<const glm::vec4> tint_span(
                        &lod_colors[object.selected], 1);
                    (void)object.material.get()->setUniform(
                        1, std::as_bytes(world_span));
                    (void)object.material.get()->setUniform(
                        2, std::as_bytes(vp_span));
                    (void)object.material.get()->setUniform(
                        3, std::as_bytes(tint_span));
                }
            } else {
                const float orbit =
                    0.35f + 0.22f * std::sin(time * 0.10f);
                camera.setPerspective(
                    45.0f,
                    static_cast<float>(window.width()) / window.height(),
                    0.1f, 150.0f);
                camera.lookAt(
                    glm::vec3(std::sin(orbit) * 42.0f, 16.0f,
                              std::cos(orbit) * 42.0f),
                    glm::vec3(0.0f, 0.0f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));

                const glm::mat4 view_projection = camera.viewProjection();
                const std::span<const glm::mat4> vp_span(
                    &view_projection, 1);
                const glm::mat4 identity(1.0f);
                const std::span<const glm::mat4> identity_span(
                    &identity, 1);
                (void)terrain_material.get()->setUniform(
                    1, std::as_bytes(identity_span));
                (void)terrain_material.get()->setUniform(
                    2, std::as_bytes(vp_span));

                for (Chunk& chunk : chunks) {
                    const float distance =
                        glm::length(camera.position() - chunk.center);
                    if (distance < 24.0f) {
                        chunk.selected = 0;
                    } else if (distance < 45.0f) {
                        chunk.selected = 1;
                    } else {
                        chunk.selected = 2;
                    }
                }
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
