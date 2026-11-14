#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/SourceHanSans-Regular.otf";
    CLI::App app{"Loom text_sdf sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    CLI11_PARSE(app, argc, argv);

    using loom::samples::FontAtlas;
    using loom::samples::GlyphRenderMode;
    using loom::samples::TextLine;
    using loom::samples::TextRenderer;
    using loom::samples::TextStyle;

    const std::string text =
        "SDF Text\n"
        "FreeType signed distance field\n"
        "清晰缩放 · 轮廓 · 填充\n"
        "SDF glyphs stay sharp at large sizes";
    const std::vector<int> sizes = {36, 48, 96};

    FontAtlas atlas;
    std::string error;
    if (!atlas.load(font_path, std::span<const int>(sizes), text, error,
                    GlyphRenderMode::Sdf, false)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: SDF Text",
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
    if (!text_renderer.initialize(renderer, atlas, LOOM_TEXT_SHADER_DIR,
                                  error, "text_sdf.frag.spv")) {
        std::fprintf(stderr, "TextRenderer::initialize failed: %s\n",
                     error.c_str());
        return 1;
    }

    const std::vector<TextLine> lines = {
        {"SDF Text",
         TextStyle{96, glm::vec4(0.96f, 0.97f, 1.0f, 1.0f), true}},
        {"FreeType signed distance field",
         TextStyle{36, glm::vec4(0.45f, 0.85f, 1.0f, 1.0f)}},
        {"清晰缩放 · 轮廓 · 填充",
         TextStyle{48, glm::vec4(1.0f, 0.66f, 0.3f, 1.0f)}},
        {"SDF glyphs stay sharp at large sizes",
         TextStyle{36, glm::vec4(0.8f, 0.84f, 0.92f, 1.0f)}},
    };

    renderer.graph().clear();
    renderer.graph().addPass("text", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                text_renderer.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext&) {
            if (!text_renderer.update(renderer, lines, window.width(),
                                      window.height(), error)) {
                std::fprintf(stderr, "TextRenderer::update failed: %s\n",
                             error.c_str());
                return false;
            }
            return true;
        });
}
