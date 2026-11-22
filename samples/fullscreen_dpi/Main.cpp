#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

int main(int argc, char** argv) {
    int frames = 0;
    bool start_fullscreen = false;
    CLI::App app{"Loom fullscreen / DPI sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_flag("--fullscreen", start_fullscreen,
                 "Start in fullscreen on the primary monitor");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Fullscreen / DPI",
        .width = 1280,
        .height = 720,
        .resizable = true,
        .fullscreen = start_fullscreen,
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

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_FULLSCREEN_SHADER_DIR) + "/object.vert.spv",
        .fragment_shader =
            std::string(LOOM_FULLSCREEN_SHADER_DIR) + "/object.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    const glm::vec4 tint(0.95f, 0.62f, 0.25f, 1.0f);
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material.get()->setUniform(3, std::as_bytes(tint_span));

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(3.0f, 2.4f, 4.5f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Fullscreen / DPI",
            "Test: F11 toggles fullscreen, R resets size, DPI scale follows",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    int frame_index = 0;
    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::F11).pressed) {
                window.setFullscreen(!window.fullscreen());
            }
            if (window.keyState(loom::Key::R).pressed) {
                window.setFullscreen(false);
                window.setSize(1280, 720);
            }
            if (frame_index % 60 == 0) {
                const loom::DpiScale scale = window.contentScale();
                std::printf(
                    "fullscreen=%d minimized=%d dpi=%.2fx%.2f "
                    "framebuffer=%ux%u\n",
                    window.fullscreen() ? 1 : 0, window.minimized() ? 1 : 0,
                    scale.x, scale.y, window.width(), window.height());
            }
            ++frame_index;

            const float time = context.frameParams().time_seconds;
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(time * 0.2f) * 5.0f, 2.4f,
                          std::cos(time * 0.2f) * 5.0f),
                glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 model =
                glm::rotate(glm::mat4(1.0f), time * 0.4f,
                            glm::vec3(0.3f, 1.0f, 0.0f));
            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> model_span(&model, 1);
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            (void)material.get()->setUniform(1, std::as_bytes(model_span));
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));
            renderer.draw(mesh.view(), material.view(), model);

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
