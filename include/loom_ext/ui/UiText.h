#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>

#include <loom/ResourceHandle.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace loom {
class Renderer;
}

namespace loom::text {
class FontAtlas;
}

namespace loom::ui {

class UiPainter;

enum class TextAlign : std::uint8_t { Left, Center, Right };
enum class TextWrap : std::uint8_t { None, Character };

struct TextRunStyle {
    int size = 16;
    Color color{255, 255, 255, 255};
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
};

struct TextMetrics {
    float width = 0.0f;
    float height = 0.0f;
    float line_height = 0.0f;
    std::uint32_t line_count = 0;
};

struct TextDrawCommand {
    std::string text;
    Rect rect;
    TextRunStyle style;
    TextAlign align = TextAlign::Left;
    TextWrap wrap = TextWrap::None;
};

/// Glyph-quad text renderer backed by loom_text's FreeType atlas. It does
/// not own the FontAtlas; the caller keeps it alive for the UiText lifetime.
class LOOM_UI_API UiText {
public:
    UiText(loom::Renderer& renderer, const text::FontAtlas& atlas);
    ~UiText();

    UiText(const UiText&) = delete;
    UiText& operator=(const UiText&) = delete;

    bool valid() const noexcept;
    TextureHandle texture() const noexcept;
    const text::FontAtlas* atlas() const noexcept;

    TextMetrics measure(std::string_view text, const TextRunStyle& style,
                        float max_width = 0.0f,
                        TextWrap wrap = TextWrap::None) const;

    void draw(UiPainter& painter, const TextDrawCommand& command) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
