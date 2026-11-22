#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_INSTANCING_SHADER_DIR
#define LOOM_INSTANCING_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom instancing sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Instancing",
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
    camera.lookAt(glm::vec3(0.0f, 2.2f, 7.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    loom::VertexLayout instance_layout;
    instance_layout.stride = static_cast<uint32_t>(sizeof(glm::mat4));
    instance_layout.input_rate = loom::VertexInputRate::PerInstance;
    instance_layout.attributes = {
        {3, loom::VertexFormat::FLOAT4, 0},
        {4, loom::VertexFormat::FLOAT4, 16},
        {5, loom::VertexFormat::FLOAT4, 32},
        {6, loom::VertexFormat::FLOAT4, 48},
    };

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_INSTANCING_SHADER_DIR) + "/instance.vert.spv",
        .fragment_shader =
            std::string(LOOM_INSTANCING_SHADER_DIR) + "/instance.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .instance_layout = instance_layout,
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    constexpr int kGridWidth = 6;
    constexpr int kGridDepth = 6;
    std::vector<glm::mat4> instances;
    instances.reserve(kGridWidth * kGridDepth);
    for (int z = 0; z < kGridDepth; ++z) {
        for (int x = 0; x < kGridWidth; ++x) {
            glm::mat4 transform = glm::translate(
                glm::mat4(1.0f),
                glm::vec3((x - (kGridWidth - 1) * 0.5f) * 0.9f, 0.0f,
                          (z - (kGridDepth - 1) * 0.5f) * 0.9f));
            transform = glm::scale(transform, glm::vec3(0.55f));
            instances.push_back(transform);
        }
    }

    auto instance_buffer = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = instances.size() * sizeof(glm::mat4),
        },
        std::as_bytes(std::span<const glm::mat4>(instances)));
    if (!instance_buffer) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     instance_buffer.error().message.c_str());
        return 1;
    }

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

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.3f,
            glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.drawInstanced(mesh, material, instance_buffer->view(),
                               static_cast<uint32_t>(instances.size()),
                               world);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
