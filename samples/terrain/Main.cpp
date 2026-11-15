#include <loom/Loom.h>
#include <loom/LoomImport.h>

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

constexpr int kChunkCount = 4;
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
    glm::vec3                    center{0.0f};
    std::array<loom::MeshOwner, 3> lod;
    uint32_t                     selected = 0;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/forest.png";
    CLI::App app{"Loom terrain sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Terrain detail texture");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Terrain",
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

    auto texture_result = loom::importTexture(texture_path);
    if (!texture_result) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto detail_texture = renderer.createTexture(
        texture_result->desc, texture_result->pixels);
    if (!detail_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     detail_texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc detail_sampler;
    detail_sampler.min_filter = loom::FilterMode::Linear;
    detail_sampler.mag_filter = loom::FilterMode::Linear;
    detail_sampler.address_u = loom::AddressMode::Repeat;
    detail_sampler.address_v = loom::AddressMode::Repeat;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        150.0f);
    camera.lookAt(glm::vec3(28.0f, 14.0f, 28.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TERRAIN_SHADER_DIR) + "/terrain.vert.spv",
        .fragment_shader =
            std::string(LOOM_TERRAIN_SHADER_DIR) + "/terrain.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0, 1, detail_sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setTexture(0, detail_texture->view());

    const std::array<uint32_t, 3> lod_segments = {16, 8, 4};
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
            for (size_t lod = 0; lod < lod_segments.size(); ++lod) {
                auto mesh = renderer.createMesh(
                    buildChunk(origin_x, origin_z, lod_segments[lod]));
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
            renderer, "Terrain",
            "Test: 4x4 chunks select 16/8/4 segment LOD by camera distance",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("terrain", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                for (const Chunk& chunk : chunks) {
                    const loom::Mesh& mesh = *chunk.lod[chunk.selected].get();
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(material.view(),
                                                mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.35f + 0.22f * std::sin(time * 0.10f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                150.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 42.0f, 16.0f,
                          std::cos(orbit) * 42.0f),
                glm::vec3(0.0f, 0.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::mat4 identity(1.0f);
            const std::span<const glm::mat4> identity_span(&identity, 1);
            (void)material.get()->setUniform(1, std::as_bytes(identity_span));
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));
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
                (void)identity;
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
