#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

std::string encodeUtf8(uint32_t codepoint) {
    std::string out;
    if (codepoint < 0x80) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return out;
}

std::vector<std::string> wrapText(const loom::samples::FontAtlas& atlas,
                                  int size, std::string_view text,
                                  float max_width) {
    std::vector<std::string> lines;
    std::string current;
    float current_width = 0.0f;

    const auto glyph_advance = [&](uint32_t codepoint) {
        const loom::samples::Glyph* glyph = atlas.glyph(size, codepoint);
        return glyph == nullptr ? 0.0f
                                : static_cast<float>(glyph->advance);
    };

    const auto flush = [&]() {
        if (!current.empty()) {
            lines.push_back(current);
            current.clear();
            current_width = 0.0f;
        }
    };

    const auto append_word = [&](const std::vector<uint32_t>& word) {
        if (word.empty()) {
            return;
        }
        float word_width = 0.0f;
        for (uint32_t codepoint : word) {
            word_width += glyph_advance(codepoint);
        }

        if (!current.empty()) {
            const float space_width = glyph_advance(' ');
            if (current_width + space_width + word_width > max_width) {
                flush();
            } else {
                current.push_back(' ');
                current_width += space_width;
            }
        }

        if (word_width > max_width) {
            for (uint32_t codepoint : word) {
                const float advance = glyph_advance(codepoint);
                if (!current.empty() &&
                    current_width + advance > max_width) {
                    flush();
                }
                current += encodeUtf8(codepoint);
                current_width += advance;
            }
            return;
        }

        for (uint32_t codepoint : word) {
            current += encodeUtf8(codepoint);
        }
        current_width += word_width;
    };

    std::vector<uint32_t> word;
    for (uint32_t codepoint :
         loom::samples::decodeUtf8(text)) {
        if (codepoint == '\n') {
            append_word(word);
            word.clear();
            flush();
        } else if (codepoint == ' ' || codepoint == '\t') {
            append_word(word);
            word.clear();
        } else {
            word.push_back(codepoint);
        }
    }
    append_word(word);
    flush();
    return lines;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/SourceHanSans-Regular.otf";
    CLI::App app{"Loom text_layout sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    CLI11_PARSE(app, argc, argv);

    using loom::samples::FontAtlas;
    using loom::samples::TextBlock;
    using loom::samples::TextLayoutOptions;
    using loom::samples::TextLine;
    using loom::samples::TextRenderer;
    using loom::samples::TextStyle;

    const std::string title = "Text Layout";
    const std::string subtitle = "UTF-8 · 自动换行 · 左 / 右对齐";
    const std::string left_text =
        "Loom 的文本布局基于 FreeType 字形图集。示例按像素宽度自动换行，"
        "支持中英文混排，并保持 UTF-8 字符边界。每一行都通过字形 advance "
        "计算宽度，换行后仍可继续使用颜色、粗体与下划线样式。";
    const std::string right_text =
        "Right-aligned text uses the same wrapped lines. Each block owns its "
        "own alignment and draw range, while all blocks share one atlas, one "
        "material and one vertex buffer. Resize the window to see the wrap "
        "width and column margins update every frame.";
    const std::string footer =
        "Left column: wrapped left-aligned text    Right column: wrapped "
        "right-aligned text";

    std::string preload_text =
        title + "\n" + subtitle + "\n" + left_text + "\n" + right_text + "\n" +
        footer;
    const std::vector<int> sizes = {20, 22, 26, 40};

    FontAtlas atlas;
    std::string error;
    if (!atlas.load(font_path, std::span<const int>(sizes), preload_text,
                    error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Text Layout",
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
        [&](const loom::FrameContext&) {
            const float margin = 70.0f;
            const float column_gap = 56.0f;
            const float column_width =
                std::max(220.0f,
                         (static_cast<float>(window.width()) - margin * 2.0f -
                          column_gap) *
                             0.5f);

            const auto make_block = [&](std::vector<std::string> wrapped,
                                        int size, glm::vec4 color,
                                        TextLayoutOptions layout) {
                TextBlock block;
                block.layout = layout;
                for (std::string& line : wrapped) {
                    block.lines.push_back(
                        {std::move(line), TextStyle{size, color}});
                }
                return block;
            };

            std::vector<TextBlock> blocks;

            TextLayoutOptions title_layout;
            title_layout.align = TextLayoutOptions::Align::Center;
            title_layout.y = 42.0f;
            title_layout.center_vertically = false;
            blocks.push_back(make_block(
                {title}, 40, glm::vec4(0.95f, 0.97f, 1.0f, 1.0f),
                title_layout));

            TextLayoutOptions subtitle_layout;
            subtitle_layout.align = TextLayoutOptions::Align::Center;
            subtitle_layout.y = 104.0f;
            subtitle_layout.center_vertically = false;
            blocks.push_back(make_block(
                {subtitle}, 26, glm::vec4(0.45f, 0.85f, 1.0f, 1.0f),
                subtitle_layout));

            TextLayoutOptions left_layout;
            left_layout.align = TextLayoutOptions::Align::Left;
            left_layout.x = margin;
            left_layout.y = 168.0f;
            left_layout.center_vertically = false;
            blocks.push_back(make_block(
                wrapText(atlas, 22, left_text, column_width), 22,
                glm::vec4(0.82f, 0.85f, 0.9f, 1.0f), left_layout));

            TextLayoutOptions right_layout;
            right_layout.align = TextLayoutOptions::Align::Right;
            right_layout.x = margin;
            right_layout.y = 168.0f;
            right_layout.center_vertically = false;
            blocks.push_back(make_block(
                wrapText(atlas, 22, right_text, column_width), 22,
                glm::vec4(1.0f, 0.68f, 0.35f, 1.0f), right_layout));

            TextLayoutOptions footer_layout;
            footer_layout.align = TextLayoutOptions::Align::Center;
            footer_layout.y = static_cast<float>(window.height()) - 64.0f;
            footer_layout.center_vertically = false;
            blocks.push_back(make_block(
                {footer}, 20, glm::vec4(0.6f, 0.66f, 0.76f, 1.0f),
                footer_layout));

            if (!text_renderer.updateBlocks(
                    renderer, blocks, window.width(), window.height(),
                    error)) {
                std::fprintf(stderr, "TextRenderer::updateBlocks failed: %s\n",
                             error.c_str());
                return false;
            }
            return true;
        });
}
