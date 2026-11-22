#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_POSTPROCESS_SHADER_DIR
#define LOOM_POSTPROCESS_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom postprocess sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Offscreen Postprocess",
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

    auto scene_mesh_result =
        renderer.createMesh(loom::geometry::triangle());
    if (!scene_mesh_result) {
        std::fprintf(stderr, "createMesh (scene) failed: %s\n",
                     scene_mesh_result.error().message.c_str());
        return 1;
    }
    auto scene_mesh = std::move(*scene_mesh_result);

    const glm::vec3 positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 1.0f},
        {1.0f, 1.0f},
        {1.0f, 0.0f},
        {0.0f, 0.0f},
    };
    loom::MeshData fullscreen = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    fullscreen.indices = {0, 1, 2, 0, 2, 3};
    if (!fullscreen.validate()) {
        std::fprintf(stderr, "fullscreen mesh validation failed\n");
        return 1;
    }

    auto fullscreen_mesh_result = renderer.createMesh(std::move(fullscreen));
    if (!fullscreen_mesh_result) {
        std::fprintf(stderr, "createMesh (fullscreen) failed: %s\n",
                     fullscreen_mesh_result.error().message.c_str());
        return 1;
    }
    auto fullscreen_mesh = std::move(*fullscreen_mesh_result);

    auto scene_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_POSTPROCESS_SHADER_DIR) + "/scene.vert.spv",
        .fragment_shader =
            std::string(LOOM_POSTPROCESS_SHADER_DIR) + "/scene.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .cull_mode = loom::CullMode::None,
    });
    if (!scene_material_result) {
        std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                     scene_material_result.error().message.c_str());
        return 1;
    }
    auto scene_material = std::move(*scene_material_result);

    auto fullscreen_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = std::string(LOOM_POSTPROCESS_SHADER_DIR) +
                             "/fullscreen.vert.spv",
            .fragment_shader = std::string(LOOM_POSTPROCESS_SHADER_DIR) +
                               "/fullscreen.frag.spv",
            .image_views = {{0}},
            .cull_mode = loom::CullMode::None,
        });
    if (!fullscreen_material_result) {
        std::fprintf(stderr, "createMaterial (fullscreen) failed: %s\n",
                     fullscreen_material_result.error().message.c_str());
        return 1;
    }
    auto fullscreen_material = std::move(*fullscreen_material_result);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture("offscreen", loom::TextureDesc{});
        builder.write(loom::ResourceHandle{offscreen});

        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& mesh = *scene_mesh.get();
            if (const loom::BufferHandle vertex_buffer = mesh.vertexBuffer()) {
                command_buffer.bindVertexBuffer(0, vertex_buffer);
            }
            command_buffer.bindMaterial(scene_material.view(),
                                        mesh.vertexLayout());
            command_buffer.draw(static_cast<uint32_t>(mesh.vertexCount()));
        });
    });
    renderer.graph().addPass("post", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{offscreen});
        builder.writeSwapchain();

        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& mesh = *fullscreen_mesh.get();
            if (const loom::BufferHandle vertex_buffer = mesh.vertexBuffer()) {
                command_buffer.bindVertexBuffer(0, vertex_buffer);
            }
            if (const loom::BufferHandle index_buffer = mesh.indexBuffer()) {
                command_buffer.bindIndexBuffer(index_buffer);
            }
            command_buffer.bindMaterial(fullscreen_material.view(),
                                        mesh.vertexLayout());
            command_buffer.drawIndexed(
                static_cast<uint32_t>(mesh.indexCount()));
        });
    });

    auto bound = fullscreen_material.get()->setTexture(0, offscreen);
    if (!bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.8f,
            glm::vec3(0.0f, 0.0f, 1.0f));
        const std::span<const glm::mat4> world_span(&world, 1);
        if (!scene_material.get()->setUniform(1,
                                              std::as_bytes(world_span))) {
            std::fprintf(stderr, "setUniform failed\n");
            return 1;
        }

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
