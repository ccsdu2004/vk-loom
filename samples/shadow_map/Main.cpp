#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom shadow_map sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Shadow Map",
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

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 3.4f, 9.0f), glm::vec3(0.0f, -0.2f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    const glm::vec3 light_direction =
        glm::normalize(glm::vec3(-0.6f, -1.0f, -0.6f));
    const glm::vec3 light_eye = -light_direction * 15.0f;
    const glm::mat4 light_view = glm::lookAt(
        light_eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 light_projection =
        glm::orthoZO(-9.0f, 9.0f, -9.0f, 9.0f, 0.1f, 50.0f);
    const glm::mat4 light_view_projection = light_projection * light_view;

    auto shadow_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_SHADOW_SHADER_DIR) + "/shadow.vert.spv",
        .fragment_shader =
            std::string(LOOM_SHADOW_SHADER_DIR) + "/shadow.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!shadow_material_result) {
        std::fprintf(stderr, "createMaterial (shadow) failed: %s\n",
                     shadow_material_result.error().message.c_str());
        return 1;
    }
    auto shadow_material = std::move(*shadow_material_result);

    const std::span<const glm::mat4> light_matrix(&light_view_projection, 1);
    if (!shadow_material.get()->setUniform(
            2, std::as_bytes(light_matrix))) {
        std::fprintf(stderr, "setUniform (light) failed\n");
        return 1;
    }

    loom::SamplerDesc shadow_sampler;
    shadow_sampler.min_filter = loom::FilterMode::Nearest;
    shadow_sampler.mag_filter = loom::FilterMode::Nearest;
    shadow_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    shadow_sampler.address_u = loom::AddressMode::ClampToEdge;
    shadow_sampler.address_v = loom::AddressMode::ClampToEdge;

    const auto create_scene_material = [&](glm::vec4 color) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_SHADOW_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_SHADOW_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {3, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, shadow_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)material->get()->setUniform(3, std::as_bytes(light_matrix));
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(4, std::as_bytes(tint));
        return std::move(*material);
    };

    auto ground_material =
        create_scene_material(glm::vec4(0.42f, 0.45f, 0.5f, 1.0f));
    auto cube_material =
        create_scene_material(glm::vec4(0.9f, 0.52f, 0.25f, 1.0f));
    if (!ground_material || !cube_material) {
        return 1;
    }

    loom::TextureHandle shadow_map;
    renderer.graph().clear();
    renderer.graph().addPass("shadow", [&](loom::PassBuilder& builder) {
        shadow_map = builder.createDepth(
            "shadow", loom::DepthDesc{
                          .format = loom::DepthFormat::D32,
                          .width = 2048,
                          .height = 2048,
                      });
        builder.write(loom::ResourceHandle{shadow_map});
        builder.submitItems(shadow_material.view());
    });
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.read(loom::ResourceHandle{shadow_map});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
    });

    if (!ground_material.get()->setTexture(0, shadow_map) ||
        !cube_material.get()->setTexture(0, shadow_map)) {
        std::fprintf(stderr, "setTexture (shadow map) failed\n");
        return 1;
    }

    struct SceneItem {
        glm::vec3 position;
        float     scale;
        float     spin;
    };
    const std::vector<SceneItem> cubes = {
        {{-2.6f, -0.45f, 0.5f}, 1.5f, 0.35f},
        {{0.0f, -0.45f, -0.6f}, 1.8f, -0.25f},
        {{2.5f, -0.45f, 0.7f}, 1.4f, 0.5f},
        {{0.9f, -0.2f, -2.4f}, 1.1f, -0.6f},
    };

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float aspect =
                static_cast<float>(window.width()) / window.height();
            camera.setPerspective(50.0f, aspect, 0.1f, 100.0f);
            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            (void)ground_material.get()->setUniform(
                2, std::as_bytes(view_projection_span));
            (void)cube_material.get()->setUniform(
                2, std::as_bytes(view_projection_span));

            const float time = context.frameParams().time_seconds;
            glm::mat4 ground =
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.3f, 0.0f));
            ground = glm::scale(ground, glm::vec3(12.0f, 0.1f, 12.0f));
            renderer.draw(mesh, ground_material, ground);

            for (size_t index = 0; index < cubes.size(); ++index) {
                const SceneItem& item = cubes[index];
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), item.position);
                world = glm::rotate(world,
                                    time * item.spin + index * 0.4f,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, glm::vec3(item.scale));
                renderer.draw(mesh, cube_material, world);
            }
            return true;
        });
}
