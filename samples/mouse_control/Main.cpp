#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom mouse_control sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Mouse Control",
        .width = 960,
        .height = 640,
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
    camera.lookAt(glm::vec3(0.0f, 0.0f, 4.5f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_MOUSE_SHADER_DIR) + "/cube.vert.spv",
        .fragment_shader =
            std::string(LOOM_MOUSE_SHADER_DIR) + "/cube.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    std::printf(
        "drag LMB: rotate | RMB: reset | wheel: zoom | close: exit\n");

    float yaw = 0.6f;
    float pitch = 0.35f;
    float distance = 4.5f;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext&) {
            const loom::MouseState& mouse = window.mouseState();

            if (mouse.left.down) {
                yaw += static_cast<float>(mouse.delta_x) * 0.01f;
                pitch += static_cast<float>(mouse.delta_y) * 0.01f;
                pitch = std::clamp(pitch, -1.45f, 1.45f);
            }
            if (mouse.right.pressed) {
                yaw = 0.6f;
                pitch = 0.35f;
                distance = 4.5f;
            }
            if (mouse.scroll_y != 0.0) {
                distance = std::clamp(
                    distance * std::exp(static_cast<float>(-mouse.scroll_y) *
                                        0.12f),
                    2.0f, 10.0f);
            }

            camera.setPerspective(
                50.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(glm::vec3(0.0f, 0.0f, distance), glm::vec3(0.0f),
                          glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            (void)material.get()->setUniform(
                2, std::as_bytes(view_projection_span));

            glm::mat4 world = glm::rotate(glm::mat4(1.0f), yaw,
                                          glm::vec3(0.0f, 1.0f, 0.0f));
            world = glm::rotate(world, pitch, glm::vec3(1.0f, 0.0f, 0.0f));
            renderer.draw(mesh, material, world);
            return true;
        });
}
