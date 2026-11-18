#pragma once

#include <loom/Loom.h>

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace loom::text {

struct TextVertex {
    glm::vec2 position;
    glm::vec2 uv;
    glm::vec4 color;
};

struct Glyph {
    glm::vec2 uv0{0.0f};
    glm::vec2 uv1{0.0f};
    uint32_t  width = 0;
    uint32_t  height = 0;
    int       bearing_x = 0;
    int       bearing_y = 0;
    int       advance = 0;
};

struct FontMetrics {
    int line_height = 0;
    int ascender = 0;
};

struct TextStyle {
    int       size = 32;
    glm::vec4 color{1.0f};
    bool      bold = false;
    bool      italic = false;
    bool      underline = false;
    bool      strikethrough = false;
};

struct TextLine {
    std::string text;
    TextStyle   style;
};

struct TextLayoutOptions {
    enum class Align {
        Center,
        Left,
        Right,
    };

    Align align = Align::Center;
    float x = 0.0f;
    float y = 0.0f;
    bool  center_vertically = true;

    bool      background = false;
    glm::vec4 background_color{0.04f, 0.05f, 0.07f, 0.75f};
    float     padding = 12.0f;
    float     line_gap = 10.0f;
};

struct TextBlock {
    std::vector<TextLine> lines;
    TextLayoutOptions     layout;
};

LOOM_TEXT_API std::vector<uint32_t> decodeUtf8(std::string_view text);

inline uint64_t glyphKey(int size, uint32_t codepoint) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(size)) << 32) |
           codepoint;
}

enum class GlyphRenderMode {
    Bitmap,
    Sdf,
};

class LOOM_TEXT_API FontAtlas {
public:
    FontAtlas();
    ~FontAtlas();
    FontAtlas(FontAtlas&&) noexcept;
    FontAtlas& operator=(FontAtlas&&) noexcept;
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    bool load(const std::string& path, std::span<const int> sizes,
              std::string_view sample_text, std::string& error,
              GlyphRenderMode render_mode = GlyphRenderMode::Bitmap,
              bool preload_ascii = true);

    const Glyph* glyph(int size, uint32_t codepoint) const;
    const FontMetrics* metrics(int size) const;

    const std::vector<std::byte>& pixels() const noexcept;
    uint32_t width() const noexcept;
    uint32_t height() const noexcept;
    const glm::vec2& solidUv() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class LOOM_TEXT_API TextRenderer {
public:
    struct DrawRange {
        uint32_t first = 0;
        uint32_t count = 0;
    };

    TextRenderer();
    ~TextRenderer();
    TextRenderer(TextRenderer&&) noexcept;
    TextRenderer& operator=(TextRenderer&&) noexcept;
    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    bool initialize(loom::Renderer& renderer, const FontAtlas& atlas,
                    const std::string& shader_dir, std::string& error,
                    const std::string& fragment_shader = "text.frag.spv");

    bool update(loom::Renderer& renderer, std::span<const TextLine> lines,
                uint32_t width, uint32_t height, std::string& error,
                const TextLayoutOptions& layout = {});

    bool updateBlocks(loom::Renderer& renderer,
                      std::span<const TextBlock> blocks, uint32_t width,
                      uint32_t height, std::string& error);

    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::text
