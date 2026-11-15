#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/PostProcess.h"
#include "../common/SampleHud.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <span>

#if defined(_WIN32)
#include <process.h>
#endif
#include <utility>

namespace {

loom::Expected<loom::MaterialOwner, loom::Error> createMaterial(
    loom::Renderer& renderer, const std::string& fragment_shader) {
    return renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_HOT_SHADER_DIR) + "/fullscreen.vert.spv",
        .fragment_shader = fragment_shader,
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .cull_mode = loom::CullMode::None,
    });
}

}  // namespace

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

    auto mesh_result = loom::samples::createFullscreenMesh(renderer);
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = createMaterial(
        renderer, std::string(LOOM_HOT_SHADER_DIR) + "/hot.frag.spv");
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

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
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(draw_mesh.indexCount()));
                hud.draw(command_buffer);
            });
    });

    const auto source_time = [&]() {
        std::error_code error;
        const auto value = std::filesystem::last_write_time(
            source_path, error);
        return error ? std::filesystem::file_time_type{} : value;
    };
    auto last_write = source_time();

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const glm::vec4 time_value(time, 0.0f, 0.0f, 0.0f);
            const std::span<const glm::vec4> time_span(&time_value, 1);
            (void)material.get()->setUniform(
                1, std::as_bytes(time_span));

            const auto current_write = source_time();
            if (current_write != last_write) {
                last_write = current_write;
                const auto temp = std::filesystem::temp_directory_path() /
                                  "loom_hot_reload.frag.spv";
                const auto native = [](std::string value) {
                    std::replace(value.begin(), value.end(), '/', '\\');
                    return value;
                };
                const std::string exe = native(glslang_path);
                const std::string source = native(source_path);
                const std::string output = native(temp.string());
#if defined(_WIN32)
                const char* arguments[] = {
                    exe.c_str(), "-V", source.c_str(), "-o",
                    output.c_str(), nullptr};
                const int result =
                    _spawnv(_P_WAIT, exe.c_str(), arguments);
#else
                std::string command = "\"" + exe + "\" -V \"" + source +
                                      "\" -o \"" + output + "\"";
                const int result = std::system(command.c_str());
#endif
                if (result != 0) {
                    std::fprintf(stderr, "shader recompile failed (%d)\n",
                                 result);
                } else {
                    auto rebuilt = createMaterial(renderer, temp.string());
                    if (rebuilt) {
                        material = std::move(*rebuilt);
                        std::fprintf(stderr, "shader reloaded: %s\n",
                                    source_path.c_str());
                    } else {
                        std::fprintf(stderr, "pipeline rebuild failed: %s\n",
                                     rebuilt.error().message.c_str());
                    }
                }
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
