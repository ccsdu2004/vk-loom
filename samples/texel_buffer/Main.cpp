#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include <vulkan/vulkan.h>

#include <glm/glm.hpp>

#include <array>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_TEXEL_SHADER_DIR
#define LOOM_TEXEL_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom texel_buffer sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Uniform Texel Buffer",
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

    const std::array<glm::vec4, 4> palette = {
        glm::vec4(0.95f, 0.25f, 0.2f, 1.0f),
        glm::vec4(0.25f, 0.85f, 0.35f, 1.0f),
        glm::vec4(0.2f, 0.45f, 0.95f, 1.0f),
        glm::vec4(0.95f, 0.8f, 0.2f, 1.0f),
    };

    auto texel_buffer = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = palette.size() * sizeof(glm::vec4),
            .usage_flags = VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
        },
        std::as_bytes(std::span<const glm::vec4>(palette)));
    if (!texel_buffer) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     texel_buffer.error().message.c_str());
        return 1;
    }

    auto texel_view = renderer.createBufferView(loom::BufferViewDesc{
        .buffer = texel_buffer->view(),
        .format = loom::TextureFormat::RGBA32_FLOAT,
        .type = loom::TexelBufferType::Uniform,
    });
    if (!texel_view) {
        std::fprintf(stderr, "createBufferView failed: %s\n",
                     texel_view.error().message.c_str());
        return 1;
    }

    const glm::vec3 positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    loom::MeshData quad = loom::mesh_data::fromPositions(
        std::span<const glm::vec3>(positions, 4));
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
            std::string(LOOM_TEXEL_SHADER_DIR) + "/texel.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXEL_SHADER_DIR) + "/texel.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .uniform_texel_buffers = {
            {0, loom::TextureFormat::RGBA32_FLOAT}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    if (auto bound = material.get()->setBufferView(0, texel_view->view());
        !bound) {
        std::fprintf(stderr, "setBufferView failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        renderer.beginFrame();
        renderer.draw(mesh, material);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
