#include <loom/Loom.h>
#include <loom_ext/effex/Effects.h>
#include <loom_ext/prototype/Prototype.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

int main(int argc, char** argv) {
    int frames = 0;
    std::string source_path = LOOM_HOT_SOURCE_FILE;
    std::string glslang_path = LOOM_GLSLANG_VALIDATOR;
    CLI::App app{"Loom shader_hot_reload sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--shader", source_path, "GLSL source to watch");
    app.add_option("--glslang", glslang_path, "glslangValidator path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Shader Hot Reload",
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

    auto mesh_result = loom::effex::createFullscreenMesh(renderer);
    if (!mesh_result) {
        std::fprintf(stderr, "createFullscreenMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    loom::prototype::PrototypeHotReloadDesc hot_desc;
    hot_desc.fragment_source = source_path;
    hot_desc.glslang_path = glslang_path;
    hot_desc.material.vertex_shader =
        std::string(LOOM_HOT_SHADER_DIR) + "/fullscreen.vert.spv";
    hot_desc.material.uniform_buffers = {
        {1, static_cast<std::uint32_t>(sizeof(glm::vec4))}};
    hot_desc.material.cull_mode = loom::CullMode::None;

    auto hot_result = loom::prototype::PrototypeHotReloadMaterial::create(
        renderer, std::move(hot_desc));
    if (!hot_result) {
        std::fprintf(stderr, "hot reload create failed: %s\n",
                     hot_result.error().message.c_str());
        return 1;
    }
    auto hot = std::move(*hot_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Shader Hot Reload",
            "Test: edit hot.frag; the pipeline rebuilds on file change",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("hot_reload", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& quad = *mesh.get();
                command_buffer.bindVertexBuffer(0, quad.vertexBuffer());
                command_buffer.bindIndexBuffer(quad.indexBuffer());
                command_buffer.bindMaterial(hot.material(),
                                            quad.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<std::uint32_t>(quad.indexCount()));
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const glm::vec4 time_value(time, 0.0f, 0.0f, 0.0f);

            const auto status = hot.poll(renderer);
            if (status ==
                loom::prototype::PrototypeHotReloadMaterial::Status::Reloaded) {
                std::fprintf(stderr, "shader reloaded: %s\n",
                             source_path.c_str());
            } else if (status == loom::prototype::PrototypeHotReloadMaterial::
                                      Status::CompileFailed) {
                std::fprintf(stderr, "shader reload failed: %s\n",
                             hot.lastError().c_str());
            }

            (void)hot.material().get()->setUniform(
                1, std::as_bytes(std::span<const glm::vec4>(&time_value, 1)));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
