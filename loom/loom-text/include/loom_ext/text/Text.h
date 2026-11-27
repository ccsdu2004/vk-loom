#pragma once

#include <loom/CommandBuffer.h>
#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/Renderer.h>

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
    NotInitialized,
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
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
};

enum class TextAlign {
    Left,
    Center,
    Right,
};

enum class TextVerticalAlign {
    Top,
    Center,
    Bottom,
};

struct TextLine {
    std::string text;
    int         size = 32;
    glm::vec4   color{1.0f};
    TextStyle   style;
};

struct TextLayoutOptions {
    TextAlign         align = TextAlign::Center;
    TextVerticalAlign vertical_align = TextVerticalAlign::Center;
    float             x = 0.0f;
    float             y = 0.0f;

    bool      background = false;
    glm::vec4 background_color{0.04f, 0.05f, 0.07f, 0.75f};
    float     padding = 12.0f;
    float     line_gap = 10.0f;
    float     wrap_width = 0.0f;
    bool      word_wrap = true;
};

struct TextBlock {
    std::vector<TextLine> lines;
    TextLayoutOptions     layout;
};

// User-facing description of one text drawing: what text to render, at which
// size and position, with which color and decoration style.
struct TextDraw {
    std::string       text;
    int               size = 32;
    glm::vec2         position{0.0f};
    glm::vec4         color{1.0f};
    TextStyle         style;
    TextAlign         align = TextAlign::Left;
    TextVerticalAlign vertical_align = TextVerticalAlign::Top;
    bool              background = false;
    glm::vec4 background_color{0.04f, 0.05f, 0.07f, 0.75f};
    float     padding = 12.0f;
    float     line_gap = 10.0f;
    float     wrap_width = 0.0f;
    bool      word_wrap = true;
};

struct TextMetrics {
    float width = 0.0f;
    float height = 0.0f;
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

struct FontAtlasOptions {
    std::vector<int> sizes{32};
    std::string      sample_text;
    GlyphRenderMode  render_mode = GlyphRenderMode::Bitmap;
    bool             preload_ascii = true;
    uint32_t         atlas_width = 2048;
    uint32_t         atlas_height = 2048;
    uint32_t         padding = 2;
};

class LOOM_TEXT_API FontAtlas {
public:
    FontAtlas();
    ~FontAtlas();
    FontAtlas(FontAtlas&&) noexcept;
    FontAtlas& operator=(FontAtlas&&) noexcept;
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    // Creates a new atlas. The previous state of the returned object is always
    // clean: on failure no FreeType resources are retained.
    static loom::Expected<FontAtlas, TextError> load(
        std::string path, const FontAtlasOptions& options = {});

    const Glyph* glyph(int size, uint32_t codepoint) const;
    const FontMetrics* metrics(int size) const;
    bool hasSize(int size) const noexcept;
    // Closest baked size, or the requested size when no sizes are loaded.
    int nearestSize(int size) const noexcept;
    bool hasGlyph(int size, uint32_t codepoint) const noexcept;

    const std::vector<std::byte>& pixels() const noexcept;
    uint32_t width() const noexcept;
    uint32_t height() const noexcept;
    const glm::vec2& solidUv() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Public naming for a loaded font. FontAtlas remains the underlying atlas type.
using Font = FontAtlas;
using FontOptions = FontAtlasOptions;

// Resolved position of one text line inside a block. Pointers refer to the
// caller-provided TextLine span and FontAtlas, both of which must outlive the
// layout result.
struct TextLineLayout {
    const TextLine*       line = nullptr;
    std::vector<uint32_t> codepoints;
    const FontMetrics*    metrics = nullptr;
    float                 text_width = 0.0f;
    float                 line_start_x = 0.0f;
    float                 baseline = 0.0f;
};

struct TextLayoutResult {
    std::vector<TextLineLayout> lines;
    TextLayoutOptions           options;
    float                       max_width = 0.0f;
    float                       total_height = 0.0f;
    float                       block_left = 0.0f;
    float                       block_top = 0.0f;
    uint32_t                    missing_glyphs = 0;
    uint32_t                    unknown_sizes = 0;
    uint32_t                    invalid_utf8 = 0;
};

class LOOM_TEXT_API TextLayout {
public:
    static TextLayoutResult build(const FontAtlas& atlas,
                                  std::span<const TextLine> lines,
                                  uint32_t width, uint32_t height,
                                  const TextLayoutOptions& options);

    // Convenience measurement for callers that only need the block size.
    static TextMetrics measure(const FontAtlas& atlas,
                               std::span<const TextLine> lines,
                               uint32_t width, uint32_t height,
                               const TextLayoutOptions& options = {});
};

class LOOM_TEXT_API TextMeshBuilder {
public:
    static void build(const FontAtlas& atlas,
                      const TextLayoutResult& layout, uint32_t width,
                      uint32_t height, std::vector<TextVertex>& vertices);
};

struct TextRendererOptions {
    std::string shader_dir;
    std::string vertex_shader = "text.vert.spv";
    std::string fragment_shader = "text.frag.spv";
    uint32_t    max_vertices = 65536;
    loom::SamplerDesc sampler = [] {
        loom::SamplerDesc desc;
        desc.min_filter = loom::FilterMode::Linear;
        desc.mag_filter = loom::FilterMode::Linear;
        desc.mipmap_mode = loom::MipmapMode::Nearest;
        desc.address_u = loom::AddressMode::ClampToEdge;
        desc.address_v = loom::AddressMode::ClampToEdge;
        desc.address_w = loom::AddressMode::ClampToEdge;
        return desc;
    }();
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

    static loom::Expected<TextRenderer, TextError> create(
        loom::Renderer& renderer, const FontAtlas& atlas,
        const TextRendererOptions& options = {});

    loom::Expected<TextUpdateStats, TextError> update(
        loom::Renderer& renderer, const FontAtlas& atlas,
        std::span<const TextLine> lines, uint32_t width, uint32_t height,
        const TextLayoutOptions& layout = {});

    loom::Expected<TextUpdateStats, TextError> updateBlocks(
        loom::Renderer& renderer, const FontAtlas& atlas,
        std::span<const TextBlock> blocks, uint32_t width, uint32_t height);

    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// High-level, user-facing text API. A painter is bound to one loaded font and
// accumulates TextDraw commands between begin() and end():
//
//   auto font = loom::text::Font::load("fonts/Inter.ttf", {.sizes = {24}});
//   auto text = loom::text::TextPainter::create(renderer, *font);
//   text->begin(width, height);
//   text->draw({.text = "Hello", .size = 24, .position = {20, 20}});
//   text->end(renderer);
//   text->render(command_buffer);
class LOOM_TEXT_API TextPainter {
public:
    TextPainter();
    ~TextPainter();
    TextPainter(TextPainter&&) noexcept;
    TextPainter& operator=(TextPainter&&) noexcept;
    TextPainter(const TextPainter&) = delete;
    TextPainter& operator=(const TextPainter&) = delete;

    static loom::Expected<TextPainter, TextError> create(
        loom::Renderer& renderer, const Font& font,
        const TextRendererOptions& options = {});

    void begin(uint32_t width, uint32_t height);
    void draw(const TextDraw& text);
    TextMetrics measure(const TextDraw& text) const;

    loom::Expected<TextUpdateStats, TextError> end(
        loom::Renderer& renderer);

    void render(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::text
