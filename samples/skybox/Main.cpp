#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_SKYBOX_SHADER_DIR
#define LOOM_SKYBOX_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    std::string face_dir =
        std::string(LOOM_DATA_DIR) + "/images/skansen";
    CLI::App app{"Loom skybox sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--faces", face_dir,
                   "Directory containing posx/negx/... cubemap faces");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Cubemap Skybox",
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

    const char* const face_names[6] = {
        "posx.jpg", "negx.jpg", "posy.jpg",
        "negy.jpg", "posz.jpg", "negz.jpg",
    };
    loom::TextureImage cube_image;
    for (int face = 0; face < 6; ++face) {
        auto imported = loom::importTexture(
            face_dir + "/" + face_names[face]);
        if (!imported) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         imported.error().message.c_str());
            return 1;
        }
        if (face == 0) {
            cube_image.desc = imported->desc;
            cube_image.desc.array_layers = 6;
            cube_image.desc.mip_levels = 1;
        } else if (imported->desc.width != cube_image.desc.width ||
                   imported->desc.height != cube_image.desc.height ||
                   imported->desc.format != cube_image.desc.format) {
            std::fprintf(stderr, "cubemap faces have mismatched formats\n");
            return 1;
        }
        cube_image.pixels.insert(cube_image.pixels.end(),
                                 imported->pixels.begin(),
                                 imported->pixels.end());
    }

    auto texture_result = renderer.createTexture(
        cube_image.desc, std::span<const std::byte>(cube_image.pixels));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto texture = std::move(*texture_result);

    auto mesh_result =
        renderer.createMesh(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_SKYBOX_SHADER_DIR) + "/skybox.vert.spv",
        .fragment_shader =
            std::string(LOOM_SKYBOX_SHADER_DIR) + "/skybox.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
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

    renderer.graph().clear();
    renderer.graph().addPass("skybox", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams& params) {
                const glm::mat4 inverse_view_projection =
                    glm::inverse(params.projection_matrix * params.view_matrix);
                const std::span<const glm::mat4> matrix(
                    &inverse_view_projection, 1);
                (void)material.get()->setUniform(
                    1, std::as_bytes(matrix));

                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(0,
                                                draw_mesh.vertexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.draw(3, 1, 0);
            });
    });

    loom::Camera camera;
    camera.setPerspective(
        55.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);

    const auto start = std::chrono::steady_clock::now();
    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();

        const float time = std::chrono::duration<float>(
                               std::chrono::steady_clock::now() - start)
                               .count();
        const float yaw = time * 0.08f;
        const float pitch = 0.15f * std::sin(time * 0.2f);
        const glm::vec3 target(std::sin(yaw) * std::cos(pitch),
                               std::sin(pitch),
                               std::cos(yaw) * std::cos(pitch));
        camera.lookAt(glm::vec3(0.0f), target,
                      glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.setCamera(&camera);

        renderer.beginFrame();
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
