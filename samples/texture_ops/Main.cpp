#include <loom/Loom.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_TEXOPS_SHADER_DIR
#define LOOM_TEXOPS_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TEXOPS_ASSET_DIR
#define LOOM_TEXOPS_ASSET_DIR "assets"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = std::atoi(argv[++i]);
        }
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Texture Operations",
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

    auto imported = loom::importTexture(
        std::string(LOOM_TEXOPS_ASSET_DIR) + "/checker.ppm");
    if (!imported) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }

    auto source_result = renderer.createTexture(
        imported->desc, std::span<const std::byte>(imported->pixels));
    if (!source_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     source_result.error().message.c_str());
        return 1;
    }
    auto source = std::move(*source_result);

    auto cleared_result = renderer.copyTexture(source.view());
    if (!cleared_result) {
        std::fprintf(stderr, "copyTexture failed: %s\n",
                     cleared_result.error().message.c_str());
        return 1;
    }
    auto cleared = std::move(*cleared_result);
    if (auto result =
            renderer.clearTexture(cleared.view(), glm::vec4(1.0f, 0.2f, 0.1f,
                                                            1.0f));
        !result) {
        std::fprintf(stderr, "clearTexture failed: %s\n",
                     result.error().message.c_str());
        return 1;
    }

    auto pixels = renderer.readTexture(cleared.view());
    if (!pixels) {
        std::fprintf(stderr, "readTexture failed: %s\n",
                     pixels.error().message.c_str());
        return 1;
    }
    std::printf("read back %zu bytes after clear\n", pixels->size());

    auto copy_result = renderer.copyTexture(source.view());
    if (!copy_result) {
        std::fprintf(stderr, "copyTexture failed: %s\n",
                     copy_result.error().message.c_str());
        return 1;
    }
    auto copy = std::move(*copy_result);

    if (auto saved = renderer.saveTexture(copy.view(), "loom_texture_ops.ppm");
        !saved) {
        std::fprintf(stderr, "saveTexture failed: %s\n",
                     saved.error().message.c_str());
        return 1;
    }
    std::printf("wrote loom_texture_ops.ppm\n");

    const glm::vec3 positions[4] = {
        {-0.9f, -0.9f, 0.0f},
        {0.9f, -0.9f, 0.0f},
        {0.9f, 0.9f, 0.0f},
        {-0.9f, 0.9f, 0.0f},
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
            std::string(LOOM_TEXOPS_SHADER_DIR) + "/ops.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXOPS_SHADER_DIR) + "/ops.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    if (auto bound = material.get()->setTexture(0, copy.view()); !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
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
