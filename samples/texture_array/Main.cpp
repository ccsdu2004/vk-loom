#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_ARRAY_SHADER_DIR
#define LOOM_ARRAY_SHADER_DIR "shaders"
#endif

#ifndef LOOM_ARRAY_ASSET_DIR
#define LOOM_ARRAY_ASSET_DIR "assets"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path = std::string(LOOM_DATA_DIR) +
                               "/images/texturearray_rocks_rgba.ktx";
    CLI::App app{"Loom texture_array sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path,
                   "Uncompressed KTX1 texture array to display");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Texture Array (KTX)",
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

    auto imported = loom::importKTX(texture_path);
    if (!imported) {
        std::fprintf(stderr, "importKTX failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }

    auto texture_result = renderer.createTexture(
        imported->desc, std::span<const std::byte>(imported->pixels));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto texture = std::move(*texture_result);

    const glm::vec3 positions[4] = {
        {-0.9f, -0.65f, 0.0f},
        {0.9f, -0.65f, 0.0f},
        {0.9f, 0.65f, 0.0f},
        {-0.9f, 0.65f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 0.0f},
        {1.0f, 0.0f},
        {1.0f, 1.0f},
        {0.0f, 1.0f},
    };
    loom::MeshData quad = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    quad.indices = {0, 1, 2, 0, 2, 3};
    if (!quad.validate()) {
        std::fprintf(stderr, "quad mesh validation failed\n");
        return 1;
    }

    auto mesh_result = renderer.createMesh(std::move(quad));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_ARRAY_SHADER_DIR) + "/array.vert.spv",
        .fragment_shader =
            std::string(LOOM_ARRAY_SHADER_DIR) + "/array.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    if (auto bound = material.get()->setTexture(0, texture.view()); !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    const float layer_count =
        static_cast<float>(std::max(1u, imported->desc.array_layers));
    const float columns = std::ceil(std::sqrt(layer_count));
    const float rows = std::ceil(layer_count / columns);
    const glm::vec4 layer_params(layer_count, columns, rows, 0.0f);
    const std::span<const glm::vec4> layer_span(&layer_params, 1);
    if (auto written =
            material.get()->setUniform(3, std::as_bytes(layer_span));
        !written) {
        std::fprintf(stderr, "setUniform (layers) failed: %s\n",
                     written.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        (void)material.get()->setUniform(2,
                                         std::as_bytes(view_projection_span));

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.25f,
            glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.draw(mesh, material, world);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
