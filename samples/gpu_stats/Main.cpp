#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 0;
    std::string export_path;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    bool disable_compute = false;
    CLI::App app{"Loom gpu_stats sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    app.add_option("--export", export_path,
                   "Write per-frame pass timings to a CSV file");
    app.add_flag("--no-compute", disable_compute,
                 "Disable the optional compute workload");
    CLI11_PARSE(app, argc, argv);

    using loom::samples::FontAtlas;
    using loom::samples::FontAtlasOptions;
    using loom::samples::TextLayoutOptions;
    using loom::samples::TextLine;
    using loom::samples::TextRenderer;
    using loom::samples::TextRendererOptions;
    using loom::samples::TextStyle;

    FontAtlas atlas;
    FontAtlasOptions atlas_options;
    atlas_options.sizes = {20, 28};
    atlas_options.sample_text =
        "GPU Stats FPS GPU ms Frame Draws Instances Pipelines "
        "Capture CSV on off export cull scene_hud forward "
        "work text E 0123456789";
    auto atlas_result = FontAtlas::load(font_path, atlas_options);
    if (!atlas_result) {
        std::fprintf(stderr, "%s\n", atlas_result.error().message.c_str());
        return 1;
    }
    atlas = std::move(*atlas_result);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: GPU Stats",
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

    TextRenderer text_renderer;
    TextRendererOptions text_options;
    text_options.shader_dir = LOOM_TEXT_SHADER_DIR;
    auto text_result = TextRenderer::create(renderer, atlas, text_options);
    if (!text_result) {
        std::fprintf(stderr, "TextRenderer::create failed: %s\n",
                     text_result.error().message.c_str());
        return 1;
    }
    text_renderer = std::move(*text_result);

    auto mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_GPU_STATS_SHADER_DIR) + "/scene.vert.spv",
        .fragment_shader =
            std::string(LOOM_GPU_STATS_SHADER_DIR) + "/scene.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    const glm::vec4 scene_tint(0.32f, 0.62f, 0.95f, 1.0f);
    const std::span<const glm::vec4> tint_span(&scene_tint, 1);
    if (auto written =
            material.get()->setUniform(3, std::as_bytes(tint_span));
        !written) {
        std::fprintf(stderr, "setUniform failed: %s\n",
                     written.error().message.c_str());
        return 1;
    }

    const bool compute_enabled = !disable_compute;
    loom::MaterialOwner compute_material;
    if (compute_enabled) {
        auto compute_material_result =
            renderer.createMaterial(loom::MaterialDesc{
                .compute_shader =
                    std::string(LOOM_GPU_STATS_SHADER_DIR) + "/work.comp.spv",
                .storage_buffers = {{0}},
            });
        if (!compute_material_result) {
            std::fprintf(stderr, "createMaterial (compute) failed: %s\n",
                         compute_material_result.error().message.c_str());
            return 1;
        }
        compute_material = std::move(*compute_material_result);
    }

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 1.1f, 7.5f),
                  glm::vec3(0.0f, -0.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::BufferHandle compute_output;
    renderer.graph().clear();
    if (compute_enabled) {
        renderer.graph().addPass("cull", [&](loom::PassBuilder& builder) {
            compute_output = builder.createBuffer(
                "compute_output",
                loom::BufferDesc{.size_bytes = 65536 * sizeof(uint32_t)});
            builder.readWrite(loom::ResourceHandle{compute_output});
            builder.setCallback(
                [&](loom::CommandBuffer& command_buffer,
                    const loom::FrameParams&) {
                    if (auto* compute =
                            command_buffer.computeCommands()) {
                        compute->bindComputeMaterial(
                            compute_material.view());
                        compute->dispatch(32, 32, 1);
                    }
                });
        });
        (void)compute_material.get()->setStorage(0, compute_output);
    }
    renderer.graph().addPass("scene_hud", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                text_renderer.draw(command_buffer);
            });
    });

    const glm::vec3 cube_positions[] = {
        {-2.4f, -1.4f, 0.0f}, {-0.8f, -1.4f, 0.0f},
        {0.8f, -1.4f, 0.0f},  {2.4f, -1.4f, 0.0f},
        {-2.4f, -0.2f, 0.0f}, {-0.8f, -0.2f, 0.0f},
        {0.8f, -0.2f, 0.0f},  {2.4f, -0.2f, 0.0f},
    };
    constexpr uint32_t kCubeCount =
        static_cast<uint32_t>(sizeof(cube_positions) /
                              sizeof(cube_positions[0]));

    float last_time = -1.0f;
    float fps = 0.0f;
    bool capture_enabled = !export_path.empty();

    struct FrameProfile {
        uint32_t frame = 0;
        float gpu_ms = 0.0f;
        std::vector<loom::GpuPassTiming> passes;
    };
    std::vector<FrameProfile> profiles;

    const int exit_code = loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::E).pressed) {
                if (capture_enabled) {
                    capture_enabled = false;
                } else {
                    if (export_path.empty()) {
                        export_path = "gpu_stats.csv";
                    }
                    profiles.clear();
                    capture_enabled = true;
                }
            }

            const float time = context.frameParams().time_seconds;
            if (last_time >= 0.0f) {
                const float delta = time - last_time;
                if (delta > 0.0f) {
                    const float instant = 1.0f / delta;
                    fps = fps == 0.0f ? instant
                                      : fps * 0.9f + instant * 0.1f;
                }
            }
            last_time = time;

            char buffer[160];
            std::vector<TextLine> lines;
            lines.push_back(
                {"GPU Stats",
                 TextStyle{28, glm::vec4(0.95f, 0.97f, 1.0f, 1.0f), true,
                           false, false, false}});

            const glm::vec4 fps_color =
                fps >= 55.0f
                    ? glm::vec4(0.45f, 1.0f, 0.55f, 1.0f)
                    : (fps >= 30.0f
                           ? glm::vec4(1.0f, 0.86f, 0.38f, 1.0f)
                           : glm::vec4(1.0f, 0.42f, 0.38f, 1.0f));
            std::snprintf(buffer, sizeof(buffer), "FPS       %.1f", fps);
            lines.push_back({buffer, TextStyle{20, fps_color}});

            std::snprintf(
                buffer, sizeof(buffer), "GPU       %.2f ms",
                renderer.gpuFrameTimeSeconds() * 1000.0f);
            lines.push_back(
                {buffer, TextStyle{20, glm::vec4(0.45f, 0.88f, 1.0f, 1.0f)}});

            std::snprintf(buffer, sizeof(buffer), "Frame     %u",
                          context.frameIndex());
            lines.push_back(
                {buffer, TextStyle{20, glm::vec4(0.72f, 0.76f, 0.84f, 1.0f)}});

            std::snprintf(buffer, sizeof(buffer), "Draws     %u",
                          kCubeCount + 1u);
            lines.push_back({buffer, TextStyle{20, glm::vec4(0.9f, 0.9f,
                                                              0.95f, 1.0f)}});
            std::snprintf(buffer, sizeof(buffer), "Instances %u",
                          kCubeCount + 1u);
            lines.push_back({buffer, TextStyle{20, glm::vec4(0.9f, 0.9f,
                                                              0.95f, 1.0f)}});
            lines.push_back(
                {"Pipelines 2",
                 TextStyle{20, glm::vec4(0.9f, 0.9f, 0.95f, 1.0f)}});

            std::snprintf(buffer, sizeof(buffer), "Capture   %s (E)",
                          capture_enabled ? "on" : "off");
            lines.push_back(
                {buffer, TextStyle{20,
                                   capture_enabled
                                       ? glm::vec4(0.45f, 1.0f, 0.55f, 1.0f)
                                       : glm::vec4(0.65f, 0.68f, 0.74f, 1.0f)}});

            if (capture_enabled) {
                FrameProfile profile;
                profile.frame = context.frameIndex();
                profile.gpu_ms = renderer.gpuFrameTimeSeconds() * 1000.0f;
                profile.passes.assign(context.gpuPassTimings().begin(),
                                      context.gpuPassTimings().end());
                profiles.push_back(std::move(profile));
            }

            for (const loom::GpuPassTiming& timing :
                 context.gpuPassTimings()) {
                std::snprintf(buffer, sizeof(buffer), "%s %.2f ms",
                              timing.name.c_str(), timing.seconds * 1000.0f);
                lines.push_back(
                    {buffer, TextStyle{20,
                                       glm::vec4(0.55f, 0.75f, 0.95f, 1.0f)}});
            }

            TextLayoutOptions layout;
            layout.align = TextLayoutOptions::Align::Left;
            layout.x = 26.0f;
            layout.y = 24.0f;
            layout.center_vertically = false;
            layout.background = true;
            layout.background_color = glm::vec4(0.03f, 0.04f, 0.06f, 0.78f);
            layout.padding = 14.0f;
            if (auto updated = text_renderer.update(
                    renderer, atlas, lines, window.width(),
                    window.height(), layout);
                !updated) {
                std::fprintf(stderr, "TextRenderer::update failed: %s\n",
                             updated.error().message.c_str());
                return false;
            }

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            (void)material.get()->setUniform(
                2, std::as_bytes(view_projection_span));

            for (uint32_t index = 0; index < kCubeCount; ++index) {
                const glm::vec3& position = cube_positions[index];
                glm::mat4 world =
                    glm::translate(glm::mat4(1.0f), position);
                world = glm::rotate(
                    world, time * (0.3f + 0.04f * index) + index * 0.7f,
                    glm::vec3(0.3f, 1.0f, 0.2f));
                world = glm::scale(world, glm::vec3(0.72f));
                renderer.draw(mesh, material, world);
            }
            return true;
        });

    if (!export_path.empty()) {
        std::ofstream csv(export_path);
        if (!csv) {
            std::fprintf(stderr, "cannot write '%s'\n", export_path.c_str());
            return exit_code == 0 ? 2 : exit_code;
        }
        csv << "frame,gpu_ms";
        size_t pass_count = 0;
        for (const FrameProfile& profile : profiles) {
            pass_count = std::max(pass_count, profile.passes.size());
        }
        for (size_t i = 0; i < pass_count; ++i) {
            csv << ",pass" << i;
        }
        csv << "\n";
        for (const FrameProfile& profile : profiles) {
            csv << profile.frame << ',' << profile.gpu_ms;
            for (const loom::GpuPassTiming& pass : profile.passes) {
                csv << ',' << pass.seconds * 1000.0f;
            }
            csv << "\n";
        }
    }
    return exit_code;
}
