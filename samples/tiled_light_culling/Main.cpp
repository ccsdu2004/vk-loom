#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/builtin/Meshes.h>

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

#include <vulkan/vulkan.h>

namespace {

constexpr uint32_t kMaxLights = 64;
constexpr uint32_t kMaxLightsPerTile = 16;
constexpr uint32_t kTileSize = 16;

struct SceneObject {
    bool                sphere = false;
    loom::MaterialOwner material;
    glm::vec3           position;
    glm::vec3           scale{1.0f};
    float               spin = 0.0f;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-005.png";
    CLI::App app{"Loom tiled_light_culling sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Albedo texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Tiled Light Culling",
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
    if (!renderer.capabilities().compute) {
        std::fprintf(stderr, "device has no compute queue\n");
        return 1;
    }

    auto texture_result = loom::importTexture(texture_path);
    if (!texture_result) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto texture = renderer.createTexture(texture_result->desc,
                                          texture_result->pixels);
    if (!texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Linear;
    sampler.mag_filter = loom::FilterMode::Linear;
    sampler.address_u = loom::AddressMode::Repeat;
    sampler.address_v = loom::AddressMode::Repeat;

    std::vector<glm::vec4> light_data(kMaxLights * 2);
    for (uint32_t i = 0; i < kMaxLights; ++i) {
        light_data[i * 2 + 0] = glm::vec4(0.0f, 0.0f, 0.0f, 2.5f);
        const float hue = static_cast<float>(i) / kMaxLights;
        light_data[i * 2 + 1] = glm::vec4(
            1.5f + 1.5f * std::sin(hue * 6.28f),
            1.5f + 1.5f * std::sin(hue * 6.28f + 2.1f),
            1.5f + 1.5f * std::sin(hue * 6.28f + 4.2f),
            1.0f);
    }
    auto light_buffer_result = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = light_data.size() * sizeof(glm::vec4),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT},
        std::as_bytes(std::span<const glm::vec4>(light_data)));
    if (!light_buffer_result) {
        std::fprintf(stderr, "createBuffer (lights) failed: %s\n",
                     light_buffer_result.error().message.c_str());
        return 1;
    }
    auto light_buffer = std::move(*light_buffer_result);

    const uint32_t tiles_x = (window.width() + kTileSize - 1) / kTileSize;
    const uint32_t tiles_y = (window.height() + kTileSize - 1) / kTileSize;
    const uint32_t tile_count = tiles_x * tiles_y;
    const uint64_t index_count =
        static_cast<uint64_t>(tile_count) * kMaxLightsPerTile;

    auto compute_material_result = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader =
            std::string(LOOM_TILED_SHADER_DIR) + "/cull.comp.spv",
        .uniform_buffers = {
            {3, static_cast<uint32_t>(sizeof(glm::mat4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
            {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .storage_buffers = {{0}, {1}, {2}},
    });
    if (!compute_material_result) {
        std::fprintf(stderr, "createMaterial (cull) failed: %s\n",
                     compute_material_result.error().message.c_str());
        return 1;
    }
    auto compute_material = std::move(*compute_material_result);
    (void)compute_material.get()->setStorage(0, light_buffer.view());

    const auto create_scene_material = [&](glm::vec4 tint) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_TILED_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_TILED_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {3, static_cast<uint32_t>(sizeof(glm::mat4))},
                {4, static_cast<uint32_t>(sizeof(glm::mat4))},
                {5, static_cast<uint32_t>(sizeof(glm::vec4))},
                {6, static_cast<uint32_t>(sizeof(glm::vec4))},
                {8, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .storage_buffers = {{0}, {1}, {2}},
            .image_views = {{7, 1, sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)material->get()->setStorage(0, light_buffer.view());
        (void)material->get()->setTexture(7, texture->view());
        const std::span<const glm::vec4> tint_span(&tint, 1);
        (void)material->get()->setUniform(8, std::as_bytes(tint_span));
        return std::move(*material);
    };

    loom::MaterialOwner ground_material =
        create_scene_material(glm::vec4(0.42f, 0.46f, 0.42f, 1.0f));
    if (!ground_material) {
        return 1;
    }

    auto ground_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(
            loom::builtin::meshes::PrimitiveOptions{
                .type = loom::builtin::meshes::PrimitiveType::Plane,
                .width = 24.0f,
                .depth = 24.0f,
                .segments_x = 4,
                .segments_z = 4}));
    auto cube_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(
            loom::builtin::meshes::PrimitiveOptions{
                .type = loom::builtin::meshes::PrimitiveType::Cube}));
    loom::builtin::meshes::PrimitiveOptions sphere_options;
    sphere_options.type = loom::builtin::meshes::PrimitiveType::Sphere;
    sphere_options.radius = 0.55f;
    sphere_options.segments = 32;
    sphere_options.rings = 16;
    auto sphere_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(sphere_options));
    if (!ground_mesh_result || !cube_mesh_result || !sphere_mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto ground_mesh = std::move(*ground_mesh_result);
    auto cube_mesh = std::move(*cube_mesh_result);
    auto sphere_mesh = std::move(*sphere_mesh_result);

    std::vector<SceneObject> objects;
    const std::array<glm::vec3, 8> positions = {
        glm::vec3(-3.0f, 0.7f, -1.0f),
        glm::vec3(0.0f, 0.8f, -2.8f),
        glm::vec3(3.0f, 0.6f, 0.5f),
        glm::vec3(-1.5f, 0.6f, 2.5f),
        glm::vec3(2.0f, 0.8f, 2.8f),
        glm::vec3(4.2f, 0.7f, -2.6f),
        glm::vec3(-4.5f, 0.7f, -3.5f),
        glm::vec3(0.5f, 0.7f, 4.8f),
    };
    const std::array<glm::vec4, 4> colors = {
        glm::vec4(0.95f, 0.55f, 0.25f, 1.0f),
        glm::vec4(0.30f, 0.62f, 0.95f, 1.0f),
        glm::vec4(0.45f, 0.85f, 0.40f, 1.0f),
        glm::vec4(0.95f, 0.35f, 0.75f, 1.0f),
    };
    for (size_t i = 0; i < positions.size(); ++i) {
        SceneObject object;
        object.sphere = i % 2 == 1;
        object.material = create_scene_material(colors[i % colors.size()]);
        object.position = positions[i];
        object.scale = object.sphere ? glm::vec3(1.0f) : glm::vec3(1.2f);
        object.spin = 0.25f + 0.08f * static_cast<float>(i);
        if (!object.material) {
            return 1;
        }
        objects.push_back(std::move(object));
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Tiled Light Culling",
            "Test: compute builds per-tile light lists; forward pass uses them",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    loom::BufferHandle tile_indices;
    loom::BufferHandle tile_counts;
    renderer.graph().clear();
    renderer.graph().addPass("cull", [&](loom::PassBuilder& builder) {
        tile_indices = builder.createBuffer(
            "tile_indices",
            loom::BufferDesc{.size_bytes = index_count * sizeof(uint32_t)});
        tile_counts = builder.createBuffer(
            "tile_counts",
            loom::BufferDesc{.size_bytes = tile_count * sizeof(uint32_t)});
        builder.readWrite(loom::ResourceHandle{tile_indices});
        builder.readWrite(loom::ResourceHandle{tile_counts});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (auto* compute = command_buffer.computeCommands()) {
                    compute->bindComputeMaterial(compute_material.view());
                    compute->dispatch(tiles_x, tiles_y, 1);
                }
            });
    });
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.read(loom::ResourceHandle{tile_indices});
        builder.read(loom::ResourceHandle{tile_counts});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw = [&](const loom::Mesh& mesh,
                                      loom::MaterialHandle material) {
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(material,
                                                mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };
                draw(*ground_mesh.get(), ground_material.view());
                for (const SceneObject& object : objects) {
                    draw(*(object.sphere ? sphere_mesh.get()
                                         : cube_mesh.get()),
                         object.material.view());
                }
                hud.draw(command_buffer);
            });
    });

    (void)compute_material.get()->setStorage(1, tile_indices);
    (void)compute_material.get()->setStorage(2, tile_counts);
    for (const SceneObject& object : objects) {
        (void)object.material.get()->setStorage(1, tile_indices);
        (void)object.material.get()->setStorage(2, tile_counts);
    }
    (void)ground_material.get()->setStorage(1, tile_indices);
    (void)ground_material.get()->setStorage(2, tile_counts);

    const glm::vec4 null_unused(0.0f);
    (void)null_unused;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.18f * std::sin(time * 0.16f);
            loom::Camera camera;
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 9.0f, 4.0f,
                          std::cos(orbit) * 9.0f),
                glm::vec3(0.0f, 0.8f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            for (uint32_t i = 0; i < kMaxLights; ++i) {
                const float angle = time * 0.6f +
                                    static_cast<float>(i) * 0.7f;
                light_data[i * 2 + 0] = glm::vec4(
                    std::cos(angle) * 5.5f,
                    0.9f + 1.8f * std::sin(time * 0.7f + i),
                    std::sin(angle) * 4.0f, 2.5f);
            }
            (void)renderer.updateBuffer(
                light_buffer.view(),
                std::as_bytes(std::span<const glm::vec4>(light_data)));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);
            const glm::vec4 compute_info(
                static_cast<float>(window.width()),
                static_cast<float>(window.height()),
                static_cast<float>(tiles_x),
                static_cast<float>(kMaxLightsPerTile));
            const glm::vec4 compute_tile(
                static_cast<float>(kTileSize),
                static_cast<float>(kMaxLights), 0.0f, 0.0f);
            const glm::vec4 forward_tile(
                static_cast<float>(kTileSize),
                static_cast<float>(tiles_x), 0.0f,
                static_cast<float>(kMaxLightsPerTile));
            const std::span<const glm::vec4> info_span(&compute_info, 1);
            const std::span<const glm::vec4> compute_tile_span(
                &compute_tile, 1);
            const std::span<const glm::vec4> forward_tile_span(
                &forward_tile, 1);
            (void)compute_material.get()->setUniform(
                3, std::as_bytes(vp_span));
            (void)compute_material.get()->setUniform(
                4, std::as_bytes(info_span));
            (void)compute_material.get()->setUniform(
                5, std::as_bytes(compute_tile_span));

            const auto update_scene_material =
                [&](loom::MaterialHandle material, const glm::mat4& world) {
                    const std::span<const glm::mat4> world_span(&world, 1);
                    (void)material.get()->setUniform(
                        3, std::as_bytes(world_span));
                    (void)material.get()->setUniform(
                        4, std::as_bytes(vp_span));
                    (void)material.get()->setUniform(
                        5, std::as_bytes(camera_span));
                    (void)material.get()->setUniform(
                        6, std::as_bytes(forward_tile_span));
                };

            const glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f));
            update_scene_material(ground_material.view(), ground_world);
            for (const SceneObject& object : objects) {
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), object.position);
                world = glm::rotate(world, time * object.spin,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, object.scale);
                update_scene_material(object.material.view(), world);
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
