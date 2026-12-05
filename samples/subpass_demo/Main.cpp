#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_SUBPASS_DEMO_SHADER_DIR
#define LOOM_SUBPASS_DEMO_SHADER_DIR "shaders"
#endif

namespace {

enum class Mode {
    Input,
    Subpasses,
    Msaa,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Input:
            return "input";
        case Mode::Subpasses:
            return "subpasses";
        case Mode::Msaa:
            return "msaa";
    }
    return "input";
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string mode_name = "input";
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/smile.png";

    CLI::App app{"Loom subpass_demo sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name, "Render path: input, subpasses or msaa")
        ->check(CLI::IsMember({"input", "subpasses", "msaa"}));
    app.add_option("--texture", texture_path,
                   "Image file applied to the scene cube in input mode");
    CLI11_PARSE(app, argc, argv);

    Mode mode = Mode::Input;
    if (mode_name == "subpasses") {
        mode = Mode::Subpasses;
    } else if (mode_name == "msaa") {
        mode = Mode::Msaa;
    }

#ifdef _WIN32
    _putenv_s("LOOM_FORCE_LEGACY_RENDER_PASS", "1");
#else
    setenv("LOOM_FORCE_LEGACY_RENDER_PASS", "1", 1);
#endif

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Subpass Demo",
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
    if (renderer.capabilities().dynamic_rendering) {
        std::fprintf(stderr,
                     "subpass_demo requires the legacy render pass path\n");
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

    auto textured_scene_mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{.with_texcoords = true}));
    if (!textured_scene_mesh_result) {
        std::fprintf(stderr, "createMesh (input scene) failed: %s\n",
                     textured_scene_mesh_result.error().message.c_str());
        return 1;
    }
    auto textured_scene_mesh = std::move(*textured_scene_mesh_result);

    auto solid_scene_mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{.with_texcoords = false}));
    if (!solid_scene_mesh_result) {
        std::fprintf(stderr, "createMesh (subpass scene) failed: %s\n",
                     solid_scene_mesh_result.error().message.c_str());
        return 1;
    }
    auto solid_scene_mesh = std::move(*solid_scene_mesh_result);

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

    auto textured_scene_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = std::string(LOOM_SUBPASS_DEMO_SHADER_DIR) +
                             "/input_scene.vert.spv",
            .fragment_shader = std::string(LOOM_SUBPASS_DEMO_SHADER_DIR) +
                               "/input_scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .image_views = {{3}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
    if (!textured_scene_material_result) {
        std::fprintf(stderr, "createMaterial (input scene) failed: %s\n",
                     textured_scene_material_result.error().message.c_str());
        return 1;
    }
    auto textured_scene_material = std::move(*textured_scene_material_result);

    auto solid_scene_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = std::string(LOOM_SUBPASS_DEMO_SHADER_DIR) +
                             "/subpass_scene.vert.spv",
            .fragment_shader = std::string(LOOM_SUBPASS_DEMO_SHADER_DIR) +
                               "/subpass_scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
    if (!solid_scene_material_result) {
        std::fprintf(stderr, "createMaterial (subpass scene) failed: %s\n",
                     solid_scene_material_result.error().message.c_str());
        return 1;
    }
    auto solid_scene_material = std::move(*solid_scene_material_result);

    auto composite_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = std::string(LOOM_SUBPASS_DEMO_SHADER_DIR) +
                             "/composite.vert.spv",
            .fragment_shader = std::string(LOOM_SUBPASS_DEMO_SHADER_DIR) +
                               "/composite.frag.spv",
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

    if (auto bound =
            textured_scene_material.get()->setTexture(3, scene_texture.view());
        !bound) {
        std::fprintf(stderr, "setTexture (scene) failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    const auto draw_mesh = [&](loom::CommandBuffer& command_buffer,
                               loom::MeshHandle mesh_handle,
                               loom::MaterialHandle material) {
        const loom::Mesh& mesh = *mesh_handle.get();
        command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
        command_buffer.bindIndexBuffer(mesh.indexBuffer());
        command_buffer.bindMaterial(material, mesh.vertexLayout());
        command_buffer.drawIndexed(
            static_cast<uint32_t>(mesh.indexCount()));
    };

    const auto draw_composite = [&](loom::CommandBuffer& command_buffer) {
        draw_mesh(command_buffer, fullscreen_mesh.view(),
                  composite_material.view());
    };

    const auto build_graph = [&](Mode next_mode) -> bool {
        loom::TextureHandle offscreen;
        loom::TextureHandle depth;
        loom::TextureHandle composite_input;

        renderer.graph().clear();

        if (next_mode == Mode::Input) {
            renderer.graph().addPass(
                "scene", [&](loom::PassBuilder& builder) {
                    offscreen =
                        builder.createTexture("offscreen", loom::TextureDesc{});
                    depth = builder.createDepth("depth", loom::DepthDesc{});
                    builder.write(loom::ResourceHandle{offscreen});
                    builder.write(loom::ResourceHandle{depth});
                    builder.setCallback(
                        [&](loom::CommandBuffer& command_buffer,
                            const loom::FrameParams&) {
                            draw_mesh(command_buffer,
                                      textured_scene_mesh.view(),
                                      textured_scene_material.view());
                        });
                });
            renderer.graph().addPass(
                "composite", [&](loom::PassBuilder& builder) {
                    builder.inputAttachment(loom::ResourceHandle{offscreen});
                    builder.writeSwapchain();
                    builder.setCallback(
                        [&](loom::CommandBuffer& command_buffer,
                            const loom::FrameParams&) {
                            draw_composite(command_buffer);
                        });
                });
            composite_input = offscreen;
        } else if (next_mode == Mode::Subpasses) {
            renderer.graph().addPass(
                "multi_subpass", [&](loom::PassBuilder& builder) {
                    offscreen =
                        builder.createTexture("offscreen", loom::TextureDesc{});
                    depth = builder.createDepth("depth", loom::DepthDesc{});
                    builder.write(loom::ResourceHandle{depth});

                    std::vector<loom::SubpassDesc> subpasses(2);
                    subpasses[0].color = offscreen;
                    subpasses[0].callback =
                        [&](loom::CommandBuffer& command_buffer,
                            const loom::FrameParams&) {
                            draw_mesh(command_buffer,
                                      solid_scene_mesh.view(),
                                      solid_scene_material.view());
                        };
                    subpasses[1].write_swapchain = true;
                    subpasses[1].inputs = {offscreen};
                    subpasses[1].callback =
                        [&](loom::CommandBuffer& command_buffer,
                            const loom::FrameParams&) {
                            draw_composite(command_buffer);
                        };
                    builder.setSubpasses(std::move(subpasses));
                });
            composite_input = offscreen;
        } else {
            if (renderer.capabilities().max_sample_count < 4) {
                std::fprintf(stderr,
                             "msaa mode requires a 4x multisample device\n");
                return false;
            }
            renderer.graph().addPass(
                "msaa_subpass", [&](loom::PassBuilder& builder) {
                    loom::TextureDesc ms_color;
                    ms_color.sample_count = 4;
                    offscreen = builder.createTexture("msaa_color", ms_color);
                    loom::DepthDesc ms_depth;
                    ms_depth.sample_count = 4;
                    depth = builder.createDepth("msaa_depth", ms_depth);
                    const loom::TextureHandle resolved = builder.createTexture(
                        "resolved_color", loom::TextureDesc{});
                    builder.write(loom::ResourceHandle{depth});

                    std::vector<loom::SubpassDesc> subpasses(2);
                    subpasses[0].color = offscreen;
                    subpasses[0].resolve_color = resolved;
                    subpasses[0].callback =
                        [&](loom::CommandBuffer& command_buffer,
                            const loom::FrameParams&) {
                            draw_mesh(command_buffer, solid_scene_mesh.view(),
                                      solid_scene_material.view());
                        };
                    subpasses[1].write_swapchain = true;
                    subpasses[1].inputs = {resolved};
                    subpasses[1].callback =
                        [&](loom::CommandBuffer& command_buffer,
                            const loom::FrameParams&) {
                            draw_composite(command_buffer);
                        };
                    builder.setSubpasses(std::move(subpasses));
                    composite_input = resolved;
                });
        }

        if (!offscreen || !depth || !composite_input) {
            std::fprintf(stderr, "graph resource creation failed\n");
            return false;
        }
        if (auto bound = composite_material.get()->setInputAttachment(
                0, composite_input);
            !bound) {
            std::fprintf(stderr, "setInputAttachment failed: %s\n",
                         bound.error().message.c_str());
            return false;
        }
        return true;
    };

    if (!build_graph(mode)) {
        return 1;
    }
    std::printf("mode: %s (1=input, 2=subpasses, 3=msaa)\n", modeName(mode));

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();

        Mode requested = mode;
        if (window.keyState(loom::Key::Num1).pressed) {
            requested = Mode::Input;
        }
        if (window.keyState(loom::Key::Num2).pressed) {
            requested = Mode::Subpasses;
        }
        if (window.keyState(loom::Key::Num3).pressed) {
            requested = Mode::Msaa;
        }
        if (requested != mode) {
            loom::detail::rendererWaitIdle(renderer);
            if (!build_graph(requested)) {
                return 1;
            }
            mode = requested;
            std::printf("mode: %s\n", modeName(mode));
        }

        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        (void)textured_scene_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        (void)solid_scene_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.6f,
            glm::vec3(0.4f, 1.0f, 0.2f));
        const std::span<const glm::mat4> world_span(&world, 1);
        (void)textured_scene_material.get()->setUniform(
            1, std::as_bytes(world_span));
        (void)solid_scene_material.get()->setUniform(
            1, std::as_bytes(world_span));

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
