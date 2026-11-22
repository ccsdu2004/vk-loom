#pragma once

#include <loom_ext/Export.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace loom::text {

enum class TextErrorCode : uint8_t {
    FontFileNotFound,
    FontInitFailed,
    EmptySizes,
    InvalidSize,
    InvalidAtlasSize,
    GlyphLoadFailed,
    UnsupportedGlyphFormat,
    AtlasFull,
    TextureCreationFailed,
    InvalidMaxVertices,
    ShaderNotFound,
    MaterialCreationFailed,
    TextureBindingFailed,
    BufferCreationFailed,
    BufferUpdateFailed,
    TextTooLong,
};

struct TextError {
    TextErrorCode code;
    std::string   message;
};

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

enum class GlyphRenderMode {
    Bitmap,
    Sdf,
};

struct TextUpdateStats {
    uint32_t vertex_count = 0;
    uint32_t draw_ranges = 0;
    uint32_t missing_glyphs = 0;
    uint32_t unknown_sizes = 0;
    uint32_t invalid_utf8 = 0;
};

struct Utf8DecodeResult {
    std::vector<uint32_t> codepoints;
    // Number of malformed byte sequences. Invalid input is replaced with '?'
    // in `codepoints`, so callers can either inspect the count or the text.
    uint32_t invalid_sequences = 0;
};

LOOM_TEXT_API Utf8DecodeResult decodeUtf8Result(std::string_view text);
LOOM_TEXT_API std::vector<uint32_t> decodeUtf8(std::string_view text);

inline uint64_t glyphKey(int size, uint32_t codepoint) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(size)) << 32) |
           codepoint;
}

}  // namespace loom::text
