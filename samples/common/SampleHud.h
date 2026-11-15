#pragma once

#include <loom/Loom.h>

#include "FreeTypeText.h"

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace loom::samples {

// Small top-left HUD shared by samples that want a title, test point and FPS.
class SampleHud {
public:
    bool initialize(Renderer& renderer, std::string_view title,
                    std::string_view test_point,
                    const std::string& shader_dir, std::string& error) {
        title_ = std::string(title);
        test_point_ = std::string(test_point);

        std::string preload = title_ + "\n" + test_point_ + "\nFPS";
        const std::vector<int> sizes = {13, 20};
        if (!font_.load(std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf",
                        std::span<const int>(sizes), preload, error)) {
            return false;
        }
        return text_.initialize(renderer, font_, shader_dir, error);
    }

    bool update(Renderer& renderer, const FrameContext& context,
                uint32_t width, uint32_t height, std::string& error) {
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

        const std::vector<TextLine> lines = {
            {title_, {20, glm::vec4(0.95f, 0.97f, 1.0f, 1.0f), true}},
            {test_point_, {13, glm::vec4(0.8f, 0.84f, 0.92f, 1.0f)}},
            {fps_text, {13, glm::vec4(0.45f, 1.0f, 0.55f, 1.0f)}},
        };

        TextLayoutOptions layout;
        layout.align = TextLayoutOptions::Align::Left;
        layout.x = 22.0f;
        layout.y = 20.0f;
        layout.center_vertically = false;
        layout.background = true;
        layout.background_color = glm::vec4(0.03f, 0.04f, 0.06f, 0.78f);
        layout.padding = 8.0f;
        layout.line_gap = 4.0f;
        return text_.update(renderer, lines, width, height, error, layout);
    }

    void draw(CommandBuffer& command_buffer) const {
        text_.draw(command_buffer);
    }

private:
    std::string title_;
    std::string test_point_;
    FontAtlas font_;
    TextRenderer text_;
    float last_time_ = -1.0f;
    float fps_ = 0.0f;
};

}  // namespace loom::samples
