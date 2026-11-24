#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/text/Text.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef LOOM_DEBUG_TOOLS_SHADER_DIR
#define LOOM_DEBUG_TOOLS_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TEXT_SHADER_DIR
#define LOOM_TEXT_SHADER_DIR "text_shaders"
#endif

#ifndef LOOM_DATA_DIR
#define LOOM_DATA_DIR "data"
#endif

namespace {

enum class Mode {
    Cache,
    Diagnostics,
    Fullscreen,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Cache:
            return "cache";
        case Mode::Diagnostics:
            return "diagnostics";
        case Mode::Fullscreen:
            return "fullscreen";
    }
    return "cache";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "cache") {
        mode = Mode::Cache;
        return true;
    }
    if (value == "diagnostics") {
        mode = Mode::Diagnostics;
        return true;
    }
    if (value == "fullscreen") {
        mode = Mode::Fullscreen;
        return true;
    }
    return false;
}

std::string shader(const char* name) {
    return std::string(LOOM_DEBUG_TOOLS_SHADER_DIR) + "/" + name;
}

loom::MaterialOwner createObjectMaterial(loom::Renderer& renderer,
                                         loom::BlendMode blend_mode,
                                         bool depth_write,
                                         const glm::vec4& tint) {
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader("object.vert.spv"),
        .fragment_shader = shader("object.frag.spv"),
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .depth_write = depth_write,
        .blend_mode = blend_mode,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material) {
        return {};
    }
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material->get()->setUniform(3, std::as_bytes(tint_span));
    return std::move(*material);
}

loom::MaterialOwner createDiagnosticsMaterial(loom::Renderer& renderer) {
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader("debug.vert.spv"),
        .fragment_shader = shader("debug.frag.spv"),
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material) {
        return {};
    }
    const glm::vec4 tint(0.35f, 0.72f, 0.95f, 1.0f);
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material->get()->setUniform(3, std::as_bytes(tint_span));
    return std::move(*material);
}

class DebugHud {
public:
    bool initialize(loom::Renderer& renderer, std::string_view title,
                    std::string_view hint, const std::string& font_path,
                    const std::string& shader_dir, std::string& error) {
        title_ = std::string(title);
        hint_ = std::string(hint);

        const std::string preload =
            title_ + "\n" + hint_ +
            "\nFPS 000.0\nmode cache diagnostics fullscreen "
            "pipeline(s) bytes pass ms unavailable";
        loom::text::FontAtlasOptions atlas_options;
        atlas_options.sizes = {13, 20};
        atlas_options.sample_text = preload;
        auto atlas = loom::text::FontAtlas::load(font_path, atlas_options);
        if (!atlas) {
            error = atlas.error().message;
            return false;
        }
        font_ = std::move(*atlas);

        loom::text::TextRendererOptions renderer_options;
        renderer_options.shader_dir = shader_dir;
        auto text =
            loom::text::TextRenderer::create(renderer, font_, renderer_options);
        if (!text) {
            error = text.error().message;
            return false;
        }
        text_ = std::move(*text);
        return true;
    }

    bool update(loom::Renderer& renderer, const loom::FrameContext& context,
                uint32_t width, uint32_t height, Mode mode,
                const std::vector<std::string>& details, std::string& error) {
        const float time = context.frameParams().time_seconds;
        if (last_time_ >= 0.0f) {
            const float delta = time - last_time_;
            if (delta > 0.0f) {
                const float instant = 1.0f / delta;
                fps_ = fps_ == 0.0f ? instant : fps_ * 0.9f + instant * 0.1f;
            }
        }
        last_time_ = time;

        char fps_text[64];
        std::snprintf(fps_text, sizeof(fps_text), "FPS       %.1f", fps_);

        std::vector<loom::text::TextLine> lines = {
            {title_, 20, glm::vec4(0.95f, 0.97f, 1.0f, 1.0f), loom::text::TextStyle{true}},
            {hint_, 13, glm::vec4(0.8f, 0.84f, 0.92f, 1.0f), {}},
            {std::string("mode      ") + modeName(mode),
             13, glm::vec4(0.62f, 0.86f, 1.0f, 1.0f), loom::text::TextStyle{true}},
            {fps_text, 13, glm::vec4(0.45f, 1.0f, 0.55f, 1.0f), {}},
        };
        for (const std::string& detail : details) {
            lines.push_back(
                {detail, 13, glm::vec4(0.85f, 0.9f, 0.98f, 1.0f), {}});
        }

        loom::text::TextLayoutOptions layout;
        layout.align = loom::text::TextAlign::Left;
        layout.x = 22.0f;
        layout.y = 20.0f;
        layout.vertical_align = loom::text::TextVerticalAlign::Top;
        layout.background = true;
        layout.background_color = glm::vec4(0.03f, 0.04f, 0.06f, 0.78f);
        layout.padding = 8.0f;
        layout.line_gap = 4.0f;
        auto updated =
            text_.update(renderer, font_, lines, width, height, layout);
        if (!updated) {
            error = updated.error().message;
            return false;
        }
        return true;
    }

    void draw(loom::CommandBuffer& command_buffer) const {
        text_.draw(command_buffer);
    }

private:
    std::string title_;
    std::string hint_;
    loom::text::FontAtlas font_;
    loom::text::TextRenderer text_;
    float last_time_ = -1.0f;
    float fps_ = 0.0f;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string initial_mode = "cache";
    std::string cache_path = "debug_tools_pipeline_cache.bin";
    std::string font_path = std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    bool start_fullscreen = false;

    CLI::App app{"Loom debug tools sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", initial_mode,
                   "Initial mode: cache, diagnostics, fullscreen");
    app.add_option("--cache", cache_path,
                   "Pipeline cache file to load/save");
    app.add_option("--font", font_path, "Path to a TTF/OTF font for the HUD");
    app.add_flag("--fullscreen", start_fullscreen,
                 "Start in fullscreen on the primary monitor");
    CLI11_PARSE(app, argc, argv);

    Mode mode = Mode::Cache;
    if (!parseMode(initial_mode, mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using cache\n",
                     initial_mode.c_str());
        mode = Mode::Cache;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Debug Tools",
        .width = 1280,
        .height = 720,
        .resizable = true,
        .fullscreen = start_fullscreen,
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

    if (auto loaded = renderer.loadPipelineCache(cache_path); loaded) {
        std::printf("pipeline cache loaded from %s\n", cache_path.c_str());
    } else {
        std::printf("pipeline cache not loaded (%s); starting fresh\n",
                    loaded.error().message.c_str());
    }

    auto mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    std::vector<loom::MaterialOwner> object_materials;
    object_materials.push_back(createObjectMaterial(
        renderer, loom::BlendMode::Opaque, true,
        glm::vec4(0.95f, 0.52f, 0.22f, 1.0f)));
    object_materials.push_back(createObjectMaterial(
        renderer, loom::BlendMode::AlphaBlend, false,
        glm::vec4(0.25f, 0.62f, 0.95f, 0.6f)));
    object_materials.push_back(createObjectMaterial(
        renderer, loom::BlendMode::Additive, false,
        glm::vec4(0.45f, 0.95f, 0.5f, 0.8f)));
    for (const loom::MaterialOwner& material : object_materials) {
        if (!material) {
            std::fprintf(stderr, "createMaterial failed\n");
            return 1;
        }
    }

    loom::MaterialOwner diagnostics_material =
        createDiagnosticsMaterial(renderer);
    if (!diagnostics_material) {
        std::fprintf(stderr, "createDiagnosticsMaterial failed\n");
        return 1;
    }

    std::vector<glm::mat4> base_models = {
        glm::translate(glm::mat4(1.0f), glm::vec3(-1.8f, 0.0f, 0.0f)),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.2f, 0.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(1.15f)),
        glm::translate(glm::mat4(1.0f), glm::vec3(1.8f, -0.1f, 0.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(0.9f)),
    };

    loom::QueryPoolOwner query_pool;
    if (renderer.capabilities().pipeline_statistics_query) {
        auto pool = renderer.createQueryPool(loom::QueryPoolDesc{
            .type = loom::QueryType::PipelineStatistics,
            .count = 1,
        });
        if (pool) {
            query_pool = std::move(*pool);
        }
    }
    bool query_pool_used = false;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 2.6f, 7.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    const auto addDefaultForwardPass = [&]() {
        renderer.graph().clear();
        renderer.graph().addPass("forward", [](loom::PassBuilder& builder) {
            const loom::TextureHandle depth =
                builder.createDepth("depth", loom::DepthDesc{});
            builder.write(loom::ResourceHandle{depth});
            builder.writeSwapchain();
            builder.submitItems();
        });
    };

    const auto addDiagnosticsPass = [&]() {
        renderer.graph().clear();
        renderer.graph().addPass(
            "diagnostics", [&](loom::PassBuilder& builder) {
                builder.writeSwapchain();
                builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                        const loom::FrameParams&) {
                    command_buffer.debugMarkerBegin(
                        "diagnostics: cube",
                        glm::vec4(0.3f, 0.8f, 1.0f, 1.0f));
                    command_buffer.bindVertexBuffer(
                        0, mesh.get()->vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.get()->indexBuffer());
                    command_buffer.bindMaterial(
                        diagnostics_material.view(),
                        mesh.get()->vertexLayout());
                    auto* queries = command_buffer.queryCommands();
                    if (queries != nullptr && query_pool) {
                        queries->beginQuery(query_pool.view(), 0);
                    }
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.get()->indexCount()));
                    if (queries != nullptr && query_pool) {
                        queries->endQuery(query_pool.view());
                    }
                    command_buffer.debugMarkerEnd();
                });
            });
    };

    const auto configureGraph = [&](Mode candidate) {
        if (candidate == Mode::Diagnostics) {
            addDiagnosticsPass();
        } else {
            addDefaultForwardPass();
        }
    };

    configureGraph(mode);

    DebugHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Debug Tools",
            "1 cache | 2 diagnostics | 3 fullscreen | F11/R in fullscreen",
            font_path, LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "DebugHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    std::printf("mode: %s (1=cache, 2=diagnostics, 3=fullscreen)\n",
                modeName(mode));

    int result = 0;
    int rendered = 0;
    int frame_index = 0;
    Mode configured_mode = mode;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();

        if (window.keyState(loom::Key::Num1).pressed) {
            mode = Mode::Cache;
        } else if (window.keyState(loom::Key::Num2).pressed) {
            mode = Mode::Diagnostics;
        } else if (window.keyState(loom::Key::Num3).pressed) {
            mode = Mode::Fullscreen;
        }

        if (mode == Mode::Fullscreen) {
            if (window.keyState(loom::Key::F11).pressed) {
                window.setFullscreen(!window.fullscreen());
            }
            if (window.keyState(loom::Key::R).pressed) {
                window.setFullscreen(false);
                window.setSize(1280, 720);
            }
        }

        if (mode != configured_mode) {
            configureGraph(mode);
            configured_mode = mode;
            std::printf("mode: %s\n", modeName(mode));
        }

        const loom::FrameContext context = renderer.beginFrame();
        if (!context) {
            continue;
        }

        if (mode == Mode::Diagnostics && query_pool) {
            if (auto* queries = context.commandBuffer().queryCommands();
                queries != nullptr) {
                queries->resetQueryPool(query_pool.view());
                query_pool_used = true;
            }
        }

        const float time = context.frameParams().time_seconds;
        const glm::mat4 view_projection = [&]() {
            if (mode == Mode::Cache) {
                const float orbit = 0.22f * std::sin(time * 0.14f);
                camera.setPerspective(
                    45.0f,
                    static_cast<float>(window.width()) / window.height(),
                    0.1f, 100.0f);
                camera.lookAt(glm::vec3(std::sin(orbit) * 7.0f, 2.6f,
                                        std::cos(orbit) * 7.0f),
                              glm::vec3(0.0f),
                              glm::vec3(0.0f, 1.0f, 0.0f));
            } else if (mode == Mode::Diagnostics) {
                const float orbit = 0.2f * std::sin(time * 0.18f);
                camera.setPerspective(
                    45.0f,
                    static_cast<float>(window.width()) / window.height(),
                    0.1f, 100.0f);
                camera.lookAt(glm::vec3(std::sin(orbit) * 5.6f, 2.4f,
                                        std::cos(orbit) * 5.6f),
                              glm::vec3(0.0f),
                              glm::vec3(0.0f, 1.0f, 0.0f));
            } else {
                camera.setPerspective(
                    45.0f,
                    static_cast<float>(window.width()) / window.height(),
                    0.1f, 100.0f);
                camera.lookAt(
                    glm::vec3(std::sin(time * 0.2f) * 5.0f, 2.4f,
                              std::cos(time * 0.2f) * 5.0f),
                    glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            }
            return camera.viewProjection();
        }();

        const glm::mat4 diagnostics_model =
            glm::rotate(glm::mat4(1.0f), time * 0.45f,
                        glm::vec3(0.35f, 1.0f, 0.0f));
        const glm::mat4 fullscreen_model =
            glm::rotate(glm::mat4(1.0f), time * 0.4f,
                        glm::vec3(0.3f, 1.0f, 0.0f));
        const std::span<const glm::mat4> vp_span(&view_projection, 1);

        if (mode == Mode::Cache) {
            for (size_t index = 0; index < object_materials.size(); ++index) {
                (void)object_materials[index].get()->setUniform(
                    2, std::as_bytes(vp_span));
                const glm::mat4 model = glm::rotate(
                    base_models[index], time * (0.35f + 0.12f * index),
                    glm::vec3(0.0f, 1.0f, 0.0f));
                renderer.draw(mesh.view(), object_materials[index].view(),
                              model);
            }
        } else if (mode == Mode::Diagnostics) {
            const std::span<const glm::mat4> model_span(
                &diagnostics_model, 1);
            (void)diagnostics_material.get()->setUniform(
                1, std::as_bytes(model_span));
            (void)diagnostics_material.get()->setUniform(
                2, std::as_bytes(vp_span));
        } else {
            const std::span<const glm::mat4> model_span(&fullscreen_model, 1);
            (void)object_materials[0].get()->setUniform(
                1, std::as_bytes(model_span));
            (void)object_materials[0].get()->setUniform(
                2, std::as_bytes(vp_span));
            renderer.draw(mesh.view(), object_materials[0].view(),
                          fullscreen_model);
        }

        std::vector<std::string> details;
        {
            char line[128];
            std::snprintf(line, sizeof(line),
                          "cache     %zu pipeline(s), %zu bytes",
                          renderer.pipelineCount(),
                          renderer.pipelineCacheSize());
            details.emplace_back(line);
        }

        if (mode == Mode::Diagnostics) {
            const std::span<const loom::GpuPassTiming> timings =
                context.gpuPassTimings();
            if (timings.empty()) {
                details.emplace_back("pass timings unavailable");
            } else {
                for (const loom::GpuPassTiming& timing : timings) {
                    char line[128];
                    std::snprintf(line, sizeof(line), "pass %-8s %.2f ms",
                                  timing.name.c_str(),
                                  timing.seconds * 1000.0f);
                    details.emplace_back(line);
                }
            }
        } else if (mode == Mode::Fullscreen) {
            const loom::DpiScale scale = window.contentScale();
            char line[160];
            std::snprintf(
                line, sizeof(line),
                "fullscreen %d minimized %d dpi %.2fx%.2f fb %ux%u",
                window.fullscreen() ? 1 : 0, window.minimized() ? 1 : 0,
                scale.x, scale.y, window.width(), window.height());
            details.emplace_back(line);
            if (frame_index % 60 == 0) {
                std::printf(
                    "fullscreen=%d minimized=%d dpi=%.2fx%.2f "
                    "framebuffer=%ux%u\n",
                    window.fullscreen() ? 1 : 0, window.minimized() ? 1 : 0,
                    scale.x, scale.y, window.width(), window.height());
            }
        }

        if (!hud.update(renderer, context, window.width(), window.height(),
                        mode, details, hud_error)) {
            std::fprintf(stderr, "DebugHud::update failed: %s\n",
                         hud_error.c_str());
            result = 1;
            break;
        }

        renderer.endFrame();
        ++rendered;
        ++frame_index;
    }

    if (query_pool_used) {
        auto values = renderer.readQueryPool(query_pool.view());
        if (values && values->size() >= 4) {
            std::printf(
                "pipeline statistics: input vertices=%llu primitives=%llu "
                "vertex invocations=%llu fragment invocations=%llu\n",
                static_cast<unsigned long long>((*values)[0]),
                static_cast<unsigned long long>((*values)[1]),
                static_cast<unsigned long long>((*values)[2]),
                static_cast<unsigned long long>((*values)[3]));
        }
    } else if (!query_pool) {
        std::printf("pipeline statistics queries are not supported\n");
    }

    const size_t cache_size = renderer.pipelineCacheSize();
    const size_t pipeline_count = renderer.pipelineCount();
    if (auto saved = renderer.savePipelineCache(cache_path); saved) {
        std::printf("saved %zu pipeline(s), %zu-byte cache to %s\n",
                    pipeline_count, cache_size, cache_path.c_str());
    } else {
        std::fprintf(stderr, "savePipelineCache failed: %s\n",
                     saved.error().message.c_str());
        result = 1;
    }
    return result;
}
