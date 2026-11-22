#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_INPUT_SHADER_DIR
#define LOOM_INPUT_SHADER_DIR "shaders"
#endif

namespace {

loom::MeshData makeTexturedCube() {
    const glm::vec3 positions[24] = {
        {-0.5f, -0.5f, 0.5f},  {0.5f, -0.5f, 0.5f},
        {0.5f, 0.5f, 0.5f},    {-0.5f, 0.5f, 0.5f},
        {0.5f, -0.5f, -0.5f},  {-0.5f, -0.5f, -0.5f},
        {-0.5f, 0.5f, -0.5f},  {0.5f, 0.5f, -0.5f},
        {0.5f, -0.5f, 0.5f},   {0.5f, -0.5f, -0.5f},
        {0.5f, 0.5f, -0.5f},   {0.5f, 0.5f, 0.5f},
        {-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, 0.5f},
        {-0.5f, 0.5f, 0.5f},   {-0.5f, 0.5f, -0.5f},
        {-0.5f, 0.5f, 0.5f},   {0.5f, 0.5f, 0.5f},
        {0.5f, 0.5f, -0.5f},   {-0.5f, 0.5f, -0.5f},
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
        {0.5f, -0.5f, 0.5f},   {-0.5f, -0.5f, 0.5f},
    };
    const glm::vec3 normals[24] = {
        {0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f},
        {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f},
        {1.0f, 0.0f, 0.0f},  {1.0f, 0.0f, 0.0f},
        {1.0f, 0.0f, 0.0f},  {1.0f, 0.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},  {0.0f, 1.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},  {0.0f, 1.0f, 0.0f},
        {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f},
        {0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f},
    };
    const glm::vec2 texcoords[24] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
    };

    std::vector<uint32_t> indices;
    indices.reserve(36);
    for (uint32_t face = 0; face < 6; ++face) {
        const uint32_t base = face * 4;
        const uint32_t face_indices[6] = {
            base, base + 1, base + 2, base, base + 2, base + 3};
        indices.insert(indices.end(), face_indices, face_indices + 6);
    }

    loom::MeshData result = loom::mesh_data::fromPositionsNormalsTexcoords(
        std::span<const glm::vec3>(positions, 24),
        std::span<const glm::vec3>(normals, 24),
        std::span<const glm::vec2>(texcoords, 24));
    result.indices = std::move(indices);
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/smile.png";
    CLI::App app{"Loom input_attachment sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path,
                   "Image file applied to the scene cube");
    CLI11_PARSE(app, argc, argv);

#ifdef _WIN32
    _putenv_s("LOOM_FORCE_LEGACY_RENDER_PASS", "1");
#else
    setenv("LOOM_FORCE_LEGACY_RENDER_PASS", "1", 1);
#endif

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Input Attachment",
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
    if (!renderer.capabilities().subpass_input) {
        std::fprintf(stderr, "Input attachments are not available\n");
        return 1;
    }

    auto imported_texture = loom::importTexture(texture_path);
    if (!imported_texture) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     imported_texture.error().message.c_str());
        return 1;
    }
    auto texture_result = renderer.createTexture(
        imported_texture->desc,
        std::span<const std::byte>(imported_texture->pixels));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto scene_texture = std::move(*texture_result);

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 1.2f, 4.5f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto scene_mesh_result = renderer.createMesh(makeTexturedCube());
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
    loom::MeshData fullscreen = loom::mesh_data::fromPositions(
        std::span<const glm::vec3>(positions, 4));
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
            std::string(LOOM_INPUT_SHADER_DIR) + "/scene.vert.spv",
        .fragment_shader =
            std::string(LOOM_INPUT_SHADER_DIR) + "/scene.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{3}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!scene_material_result) {
        std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                     scene_material_result.error().message.c_str());
        return 1;
    }
    auto scene_material = std::move(*scene_material_result);

    if (auto bound = scene_material.get()->setTexture(3, scene_texture.view());
        !bound) {
        std::fprintf(stderr, "setTexture (scene) failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    auto composite_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_INPUT_SHADER_DIR) + "/composite.vert.spv",
        .fragment_shader =
            std::string(LOOM_INPUT_SHADER_DIR) + "/composite.frag.spv",
        .input_attachments = {
            {0, loom::TextureFormat::RGBA8_SRGB}},
        .cull_mode = loom::CullMode::None,
    });
    if (!composite_material_result) {
        std::fprintf(stderr, "createMaterial (composite) failed: %s\n",
                     composite_material_result.error().message.c_str());
        return 1;
    }
    auto composite_material = std::move(*composite_material_result);

    loom::TextureHandle offscreen;
    loom::TextureHandle depth;
    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture("offscreen", loom::TextureDesc{});
        depth = builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{offscreen});
        builder.write(loom::ResourceHandle{depth});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& mesh = *scene_mesh.get();
                command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(mesh.indexBuffer());
                command_buffer.bindMaterial(scene_material.view(),
                                            mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(mesh.indexCount()));
            });
    });
    renderer.graph().addPass("composite", [&](loom::PassBuilder& builder) {
        builder.inputAttachment(loom::ResourceHandle{offscreen});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& mesh = *fullscreen_mesh.get();
                command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(mesh.indexBuffer());
                command_buffer.bindMaterial(composite_material.view(),
                                            mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(mesh.indexCount()));
            });
    });

    if (!offscreen || !depth) {
        std::fprintf(stderr, "graph resource creation failed\n");
        return 1;
    }
    if (auto bound = composite_material.get()->setInputAttachment(0, offscreen);
        !bound) {
        std::fprintf(stderr, "setInputAttachment failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        (void)scene_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.6f,
            glm::vec3(0.4f, 1.0f, 0.2f));
        (void)scene_material.get()->setUniform(
            1, std::as_bytes(std::span<const glm::mat4>(&world, 1)));

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
