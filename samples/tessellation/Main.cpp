#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <string>
#include <utility>

#ifndef LOOM_TESSELLATION_SHADER_DIR
#define LOOM_TESSELLATION_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom tessellation sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Tessellation",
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

    auto mesh_result = renderer.createMesh(loom::geometry::triangle());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TESSELLATION_SHADER_DIR) + "/tess.vert.spv",
        .fragment_shader =
            std::string(LOOM_TESSELLATION_SHADER_DIR) + "/tess.frag.spv",
        .tessellation_control_shader =
            std::string(LOOM_TESSELLATION_SHADER_DIR) + "/tess.tesc.spv",
        .tessellation_evaluation_shader =
            std::string(LOOM_TESSELLATION_SHADER_DIR) + "/tess.tese.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .cull_mode = loom::CullMode::None,
        .patch_control_points = 3,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial (tessellation) failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f), context.frameParams().time_seconds, glm::vec3(0.0f, 0.0f, 1.0f));
        renderer.draw(mesh, material, world);

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
