#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/builtin/Meshes.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Rock {
    glm::vec3          position;
    glm::vec3          scale;
    loom::MaterialOwner material;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-005.png";
    CLI::App app{"Loom water sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Water pattern texture");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Water",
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
    auto pattern_texture = renderer.createTexture(
        texture_result->desc, texture_result->pixels);
    if (!pattern_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     pattern_texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc pattern_sampler;
    pattern_sampler.min_filter = loom::FilterMode::Linear;
    pattern_sampler.mag_filter = loom::FilterMode::Linear;
    pattern_sampler.address_u = loom::AddressMode::Repeat;
    pattern_sampler.address_v = loom::AddressMode::Repeat;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 3.2f, 9.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::builtin::meshes::PrimitiveOptions water_options;
    water_options.type = loom::builtin::meshes::PrimitiveType::Plane;
    water_options.width = 24.0f;
    water_options.depth = 24.0f;
    water_options.segments_x = 128;
    water_options.segments_z = 128;
    water_options.with_normals = false;
    water_options.with_texcoords = false;
    auto water_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(water_options));
    if (!water_mesh_result) {
        std::fprintf(stderr, "createMesh (water) failed: %s\n",
                     water_mesh_result.error().message.c_str());
        return 1;
    }
    auto water_mesh = std::move(*water_mesh_result);

    loom::builtin::meshes::PrimitiveOptions ground_options;
    ground_options.type = loom::builtin::meshes::PrimitiveType::Plane;
    ground_options.width = 26.0f;
    ground_options.depth = 26.0f;
    ground_options.segments_x = 2;
    ground_options.segments_z = 2;
    ground_options.with_texcoords = false;
    auto ground_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(ground_options));
    if (!ground_mesh_result) {
        std::fprintf(stderr, "createMesh (ground) failed: %s\n",
                     ground_mesh_result.error().message.c_str());
        return 1;
    }
    auto ground_mesh = std::move(*ground_mesh_result);

    loom::builtin::meshes::PrimitiveOptions cube_options;
    cube_options.type = loom::builtin::meshes::PrimitiveType::Cube;
    cube_options.with_texcoords = false;
    auto cube_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(cube_options));
    if (!cube_result) {
        std::fprintf(stderr, "createMesh (cube) failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    auto scene_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_WATER_SHADER_DIR) + "/scene.vert.spv",
        .fragment_shader =
            std::string(LOOM_WATER_SHADER_DIR) + "/scene.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!scene_material_result) {
        std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                     scene_material_result.error().message.c_str());
        return 1;
    }
    auto scene_material = std::move(*scene_material_result);

    auto water_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_WATER_SHADER_DIR) + "/water.vert.spv",
        .fragment_shader =
            std::string(LOOM_WATER_SHADER_DIR) + "/water.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{5, 1, pattern_sampler}},
        .requires_depth = true,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!water_material_result) {
        std::fprintf(stderr, "createMaterial (water) failed: %s\n",
                     water_material_result.error().message.c_str());
        return 1;
    }
    auto water_material = std::move(*water_material_result);
    (void)water_material.get()->setTexture(5, pattern_texture->view());

    const auto create_rock_material = [&](glm::vec4 color) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_WATER_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_WATER_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (rock) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint));
        return std::move(*material);
    };

    std::vector<Rock> rocks;
    const std::array<glm::vec3, 4> rock_positions = {
        glm::vec3(-2.5f, -0.25f, -1.0f),
        glm::vec3(1.8f, -0.35f, 1.6f),
        glm::vec3(3.8f, -0.15f, -2.4f),
        glm::vec3(-4.0f, -0.45f, 2.2f),
    };
    const std::array<glm::vec4, 4> rock_colors = {
        glm::vec4(0.40f, 0.36f, 0.30f, 1.0f),
        glm::vec4(0.32f, 0.38f, 0.36f, 1.0f),
        glm::vec4(0.46f, 0.40f, 0.32f, 1.0f),
        glm::vec4(0.35f, 0.34f, 0.38f, 1.0f),
    };
    for (size_t i = 0; i < rock_positions.size(); ++i) {
        rocks.push_back(Rock{
            rock_positions[i],
            glm::vec3(1.3f + 0.2f * static_cast<float>(i), 1.0f,
                      1.2f + 0.15f * static_cast<float>(i)),
            create_rock_material(rock_colors[i])});
        if (!rocks.back().material) {
            return 1;
        }
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Water",
            "Test: waves perturb normals; Fresnel blends depth and sky",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("water", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw = [&](const loom::Mesh& mesh,
                                      loom::MaterialHandle mat,
                                      const glm::mat4& world) {
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(mat, mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };

                glm::mat4 ground = glm::translate(
                    glm::mat4(1.0f), glm::vec3(0.0f, -1.2f, 0.0f));
                draw(*ground_mesh.get(), scene_material.view(), ground);
                for (const Rock& rock : rocks) {
                    glm::mat4 world = glm::translate(
                        glm::mat4(1.0f), rock.position);
                    world = glm::scale(world, rock.scale);
                    draw(*cube.get(), rock.material.view(), world);
                }
                const glm::mat4 identity(1.0f);
                draw(*water_mesh.get(), water_material.view(), identity);
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.20f * std::sin(time * 0.15f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 9.0f, 3.2f,
                          std::cos(orbit) * 9.0f),
                glm::vec3(0.0f, 0.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::vec4 time_value(time, 0.0f, 0.0f, 0.0f);
            const std::span<const glm::vec4> time_span(&time_value, 1);
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            const glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -1.2f, 0.0f));
            const glm::mat4 identity(1.0f);
            const std::span<const glm::mat4> ground_world_span(
                &ground_world, 1);
            const std::span<const glm::mat4> identity_span(&identity, 1);
            (void)scene_material.get()->setUniform(
                1, std::as_bytes(ground_world_span));
            (void)scene_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            for (Rock& rock : rocks) {
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), rock.position);
                world = glm::scale(world, rock.scale);
                const std::span<const glm::mat4> world_span(&world, 1);
                (void)rock.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)rock.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
            }
            (void)water_material.get()->setUniform(
                1, std::as_bytes(identity_span));
            (void)water_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            (void)water_material.get()->setUniform(
                3, std::as_bytes(time_span));
            (void)water_material.get()->setUniform(
                4, std::as_bytes(camera_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
