#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_TOON_SHADER_DIR
#define LOOM_TOON_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TOON_ASSET_DIR
#define LOOM_TOON_ASSET_DIR "assets"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom toon_model sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto imported = loom::importObj(
        std::string(LOOM_TOON_ASSET_DIR) + "/dragon.obj");
    if (!imported) {
        std::fprintf(stderr, "importObj failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }
    loom::MeshData mesh_data = std::move(*imported);

    const loom::BoundingBox& bounds = mesh_data.local_bounds;
    const glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    const float model_scale = 1.6f / max_extent;

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Toon Model",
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
    camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(std::move(mesh_data));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TOON_SHADER_DIR) + "/toon.vert.spv",
        .fragment_shader =
            std::string(LOOM_TOON_SHADER_DIR) + "/toon.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        auto written = material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        if (!written) {
            std::fprintf(stderr, "setUniform failed: %s\n",
                         written.error().message.c_str());
            return 1;
        }

        glm::mat4 world =
            glm::rotate(glm::mat4(1.0f),
                        context.frameParams().time_seconds * 0.5f,
                        glm::vec3(0.0f, 1.0f, 0.0f));
        world = glm::scale(world, glm::vec3(model_scale));
        world = glm::translate(world, -center);

        renderer.draw(mesh, material, world);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
