#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/SourceHanSans-Regular.otf";
    std::string title = "Loom + FreeType";
    int title_size = 64;
    CLI::App app{"Loom freetype_text sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    app.add_option("--text", title, "Title text to render (UTF-8)");
    app.add_option("--size", title_size, "Title glyph pixel size")
        ->check(CLI::PositiveNumber);
    CLI11_PARSE(app, argc, argv);

    using loom::samples::TextLine;
    using loom::samples::TextStyle;

    const std::vector<TextLine> lines = {
        {title,
         TextStyle{title_size, glm::vec4(0.95f, 0.96f, 1.0f, 1.0f), true,
                   false, false, false}},
        {"中文文字渲染",
         TextStyle{48, glm::vec4(1.0f, 0.58f, 0.22f, 1.0f), false, false,
                   false, false}},
        {"Underline style",
         TextStyle{36, glm::vec4(0.38f, 0.82f, 1.0f, 1.0f), false, false,
                   true, false}},
        {"Strikethrough style",
         TextStyle{36, glm::vec4(0.48f, 1.0f, 0.58f, 1.0f), false, false,
                   false, true}},
        {"Bold + italic style",
         TextStyle{32, glm::vec4(1.0f, 0.55f, 0.78f, 1.0f), true, true,
                   false, false}},
    };

    std::vector<int> sizes = {24, 32, 36, 48, title_size};
    std::sort(sizes.begin(), sizes.end());
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());

    std::string preload_text;
    for (const TextLine& line : lines) {
        preload_text += line.text;
        preload_text += '\n';
    }

    loom::samples::FontAtlas atlas;
    std::string error;
    if (!atlas.load(font_path, std::span<const int>(sizes), preload_text,
                    error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: FreeType Text",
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

    loom::samples::TextRenderer text_renderer;
    if (!text_renderer.initialize(renderer, atlas, LOOM_TEXT_SHADER_DIR,
                                  error)) {
        std::fprintf(stderr, "TextRenderer::initialize failed: %s\n",
                     error.c_str());
        return 1;
    }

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
        [&](const loom::FrameContext& context) {
            std::vector<TextLine> frame_lines = lines;
            frame_lines.push_back(
                {"Frame " + std::to_string(context.frameIndex()),
                 TextStyle{24, glm::vec4(0.62f, 0.68f, 0.78f, 1.0f), false,
                           false, false, false}});

            if (!text_renderer.update(renderer, frame_lines, window.width(),
                                      window.height(), error)) {
                std::fprintf(stderr, "TextRenderer::update failed: %s\n",
                             error.c_str());
                return false;
            }
            return true;
        });
}
