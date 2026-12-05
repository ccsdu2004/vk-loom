#include <loom/Loom.h>
#include <loom_ext/effex/Effects.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_SMAA_SHADER_DIR
#define LOOM_SMAA_SHADER_DIR "shaders"
#endif

namespace {

template <typename T>
bool setUniform(loom::MaterialOwner& material, std::uint32_t binding,
                const T& value) {
    return static_cast<bool>(material.get()->setUniform(
        binding, std::as_bytes(std::span<const T>(&value, 1))));
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom smaa_demo: LUT-free morphological AA"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Morphological AA",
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

    auto cube_result = renderer.createMesh(*loom::geometry::makeCube(
        loom::geometry::CubeOptions{.with_texcoords = false}));
    if (!cube_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    auto fullscreen_result = loom::effex::createFullscreenMesh(renderer);
    if (!fullscreen_result) {
        std::fprintf(stderr, "createFullscreenMesh failed: %s\n",
                     fullscreen_result.error().message.c_str());
        return 1;
    }
    auto fullscreen = std::move(*fullscreen_result);

    const std::string shader_dir = LOOM_SMAA_SHADER_DIR;

    auto scene_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader_dir + "/scene.vert.spv",
        .fragment_shader = shader_dir + "/scene.frag.spv",
        .uniform_buffers = {
            {1, static_cast<std::uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<std::uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!scene_material_result) {
        std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                     scene_material_result.error().message.c_str());
        return 1;
    }
    auto scene_material = std::move(*scene_material_result);

    auto edge_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader_dir + "/fullscreen.vert.spv",
        .fragment_shader = shader_dir + "/edge.frag.spv",
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!edge_material_result) {
        std::fprintf(stderr, "createMaterial (edge) failed: %s\n",
                     edge_material_result.error().message.c_str());
        return 1;
    }
    auto edge_material = std::move(*edge_material_result);

    auto blend_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader_dir + "/fullscreen.vert.spv",
        .fragment_shader = shader_dir + "/blend.frag.spv",
        .image_views = {{0}, {1}},
        .cull_mode = loom::CullMode::None,
    });
    if (!blend_material_result) {
        std::fprintf(stderr, "createMaterial (blend) failed: %s\n",
                     blend_material_result.error().message.c_str());
        return 1;
    }
    auto blend_material = std::move(*blend_material_result);

    loom::TextureHandle scene_color;
    loom::TextureHandle depth;
    loom::TextureHandle edges;

    const auto draw_mesh = [&](loom::CommandBuffer& command_buffer,
                               loom::MeshHandle mesh_handle,
                               loom::MaterialHandle material) {
        const loom::Mesh& mesh = *mesh_handle.get();
        command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
        command_buffer.bindIndexBuffer(mesh.indexBuffer());
        command_buffer.bindMaterial(material, mesh.vertexLayout());
        command_buffer.drawIndexed(
            static_cast<std::uint32_t>(mesh.indexCount()));
    };

    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        loom::TextureDesc color_desc;
        color_desc.format = loom::TextureFormat::RGBA8_SRGB;
        scene_color = builder.createTexture("scene_color", color_desc);
        depth = builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{depth});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, cube.view(), scene_material.view());
            });
    });
    renderer.graph().addPass("edge", [&](loom::PassBuilder& builder) {
        loom::TextureDesc edge_desc;
        edge_desc.format = loom::TextureFormat::R8_UNORM;
        edges = builder.createTexture("edges", edge_desc);
        builder.read(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{edges});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, fullscreen.view(),
                          edge_material.view());
            });
    });
    renderer.graph().addPass("blend", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{scene_color});
        builder.read(loom::ResourceHandle{edges});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, fullscreen.view(),
                          blend_material.view());
            });
    });

    if (!scene_color || !depth || !edges) {
        std::fprintf(stderr, "graph resource creation failed\n");
        return 1;
    }

    (void)edge_material.get()->setTexture(0, scene_color);
    (void)blend_material.get()->setTexture(0, scene_color);
    (void)blend_material.get()->setTexture(1, edges);

    loom::Camera camera;
    renderer.setCamera(&camera);

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const float time = context.frameParams().time_seconds;
        const float aspect =
            static_cast<float>(window.width()) /
            static_cast<float>(window.height());
        camera.setPerspective(50.0f, aspect, 0.1f, 100.0f);
        const float angle = time * 0.5f;
        camera.lookAt(glm::vec3(std::sin(angle) * 5.0f, 2.0f,
                                std::cos(angle) * 5.0f),
                      glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        const glm::mat4 world(1.0f);
        (void)setUniform(scene_material, 1, world);
        (void)setUniform(scene_material, 2, camera.viewProjection());

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
