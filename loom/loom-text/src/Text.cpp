#include <loom_ext/text/Text.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cstddef>
#include <unordered_map>
#include <utility>

namespace loom::text {

Utf8DecodeResult decodeUtf8Result(std::string_view text) {
    Utf8DecodeResult result;
    result.codepoints.reserve(text.size());

    const auto pushReplacement = [&]() {
        result.codepoints.push_back(static_cast<uint32_t>('?'));
        ++result.invalid_sequences;
    };

    for (size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        if (lead < 0x80) {
            result.codepoints.push_back(lead);
            ++i;
            continue;
        }

        size_t length = 0;
        uint32_t codepoint = 0;
        if ((lead & 0xE0) == 0xC0) {
            length = 2;
            codepoint = lead & 0x1Fu;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
            codepoint = lead & 0x0Fu;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            codepoint = lead & 0x07u;
        } else {
            pushReplacement();
            ++i;
            continue;
        }

        if (i + length > text.size()) {
            pushReplacement();
            i = text.size();
            continue;
        }

        bool valid = true;
        for (size_t j = 1; j < length; ++j) {
            const auto continuation =
                static_cast<unsigned char>(text[i + j]);
            if ((continuation & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            codepoint = (codepoint << 6) | (continuation & 0x3Fu);
        }
        if (!valid) {
            pushReplacement();
            ++i;
            continue;
        }

        const bool overlong =
            (length == 2 && codepoint < 0x80) ||
            (length == 3 && codepoint < 0x800) ||
            (length == 4 && codepoint < 0x10000);
        const bool surrogate = codepoint >= 0xD800 && codepoint <= 0xDFFF;
        if (overlong || surrogate || codepoint > 0x10FFFF) {
            pushReplacement();
            ++i;
            continue;
        }

        result.codepoints.push_back(codepoint);
        i += length;
    }
    return result;
}

std::vector<uint32_t> decodeUtf8(std::string_view text) {
    return decodeUtf8Result(text).codepoints;
}

struct FontAtlas::Impl {
    ~Impl() { reset(); }

    void reset() {
        if (face != nullptr) {
            FT_Done_Face(face);
            face = nullptr;
        }
        if (library != nullptr) {
            FT_Done_FreeType(library);
            library = nullptr;
        }
        atlas_width = 0;
        atlas_height = 0;
        pen_x = 2;
        pen_y = 2;
        row_height = 0;
        padding = 2;
        solid_uv = glm::vec2(0.0f);
        pixels.clear();
        metrics.clear();
        glyphs.clear();
    }

    Expected<void, TextError> addGlyph(int size, uint32_t codepoint);

    FT_Library library = nullptr;
    FT_Face    face = nullptr;
    uint32_t   atlas_width = 0;
    uint32_t   atlas_height = 0;
    uint32_t   pen_x = 2;
    uint32_t   pen_y = 2;
    uint32_t   row_height = 0;
    uint32_t   padding = 2;
    GlyphRenderMode render_mode = GlyphRenderMode::Bitmap;
    glm::vec2  solid_uv{0.0f};
    std::vector<std::byte> pixels;
    std::unordered_map<int, FontMetrics> metrics;
    std::unordered_map<uint64_t, Glyph> glyphs;
};

Expected<void, TextError> FontAtlas::Impl::addGlyph(int size,
                                                   uint32_t codepoint) {
    const uint64_t key = glyphKey(size, codepoint);
    if (glyphs.find(key) != glyphs.end()) {
        return {};
    }
    FT_Int32 load_flags = FT_LOAD_RENDER;
    if (render_mode == GlyphRenderMode::Sdf) {
        load_flags |= FT_LOAD_TARGET_(FT_RENDER_MODE_SDF);
    }
    if (FT_Load_Char(face, codepoint, load_flags) != 0) {
        return TextError{TextErrorCode::GlyphLoadFailed,
                         "FreeType: failed to load glyph"};
    }
    const FT_GlyphSlot slot = face->glyph;
    const FT_Bitmap& bitmap = slot->bitmap;
    if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY && bitmap.width > 0 &&
        bitmap.rows > 0) {
        return TextError{
            TextErrorCode::UnsupportedGlyphFormat,
            "FreeType: only grayscale glyph bitmaps are supported"};
    }

    const uint32_t glyph_width = bitmap.width;
    const uint32_t glyph_height = bitmap.rows;
    const uint32_t gap =
        render_mode == GlyphRenderMode::Sdf ? std::max(6u, padding)
                                            : std::max(1u, padding);
    if (pen_x + glyph_width + gap > atlas_width) {
        pen_x = padding;
        pen_y += row_height + gap;
        row_height = 0;
    }
    if (pen_y + glyph_height + gap > atlas_height) {
        return TextError{TextErrorCode::AtlasFull,
                         "FreeType: glyph atlas is full"};
    }

    if (glyph_width > 0 && glyph_height > 0 && bitmap.buffer != nullptr) {
        for (uint32_t row = 0; row < glyph_height; ++row) {
            const int source_row =
                bitmap.pitch >= 0 ? static_cast<int>(row)
                                  : static_cast<int>(glyph_height - 1 - row);
            const auto* source =
                bitmap.buffer +
                source_row * (bitmap.pitch >= 0 ? bitmap.pitch
                                                : -bitmap.pitch);
            std::byte* destination =
                pixels.data() +
                static_cast<size_t>(pen_y + row) * atlas_width + pen_x;
            for (uint32_t column = 0; column < glyph_width; ++column) {
                destination[column] = static_cast<std::byte>(source[column]);
            }
        }
    }

    Glyph glyph;
    glyph.uv0 = glm::vec2(static_cast<float>(pen_x) / atlas_width,
                          static_cast<float>(pen_y) / atlas_height);
    glyph.uv1 = glm::vec2(
        static_cast<float>(pen_x + glyph_width) / atlas_width,
        static_cast<float>(pen_y + glyph_height) / atlas_height);
    glyph.width = glyph_width;
    glyph.height = glyph_height;
    glyph.bearing_x = slot->bitmap_left;
    glyph.bearing_y = slot->bitmap_top;
    glyph.advance = static_cast<int>(slot->advance.x >> 6);
    glyphs.emplace(key, glyph);

    pen_x += glyph_width + gap;
    row_height = std::max(row_height, glyph_height);
    return {};
}

FontAtlas::FontAtlas() : impl_(std::make_unique<Impl>()) {}
FontAtlas::~FontAtlas() = default;
FontAtlas::FontAtlas(FontAtlas&&) noexcept = default;
FontAtlas& FontAtlas::operator=(FontAtlas&&) noexcept = default;

Expected<FontAtlas, TextError> FontAtlas::load(
    std::string path, const FontAtlasOptions& options) {
    if (options.sizes.empty()) {
        return TextError{TextErrorCode::EmptySizes,
                         "FontAtlasOptions::sizes must not be empty"};
    }
    for (int size : options.sizes) {
        if (size <= 0) {
            return TextError{TextErrorCode::InvalidSize,
                             "FontAtlasOptions::sizes must be > 0"};
        }
    }
    if (options.atlas_width == 0 || options.atlas_height == 0) {
        return TextError{TextErrorCode::InvalidAtlasSize,
                         "FontAtlasOptions::atlas_width/height must be > 0"};
    }

    FontAtlas atlas;
    auto& impl = *atlas.impl_;
    impl.reset();
    impl.render_mode = options.render_mode;
    impl.padding = options.padding;
    if (FT_Init_FreeType(&impl.library) != 0) {
        return TextError{TextErrorCode::FontInitFailed,
                         "FreeType: failed to initialize"};
    }
    if (FT_New_Face(impl.library, path.c_str(), 0, &impl.face) != 0) {
        return TextError{TextErrorCode::FontFileNotFound,
                         "FreeType: cannot open '" + path + "'"};
    }

    impl.atlas_width = options.atlas_width;
    impl.atlas_height = options.atlas_height;
    impl.pen_x = options.padding;
    impl.pen_y = options.padding;
    impl.pixels.assign(
        static_cast<size_t>(impl.atlas_width) * impl.atlas_height,
        std::byte{0});
    if (!impl.pixels.empty()) {
        impl.pixels[0] = std::byte{0xFF};
    }
    impl.solid_uv = glm::vec2(0.5f / impl.atlas_width,
                              0.5f / impl.atlas_height);

    const std::vector<uint32_t> codepoints =
        decodeUtf8Result(options.sample_text).codepoints;
    for (int size : options.sizes) {
        if (FT_Set_Pixel_Sizes(impl.face, 0,
                               static_cast<FT_UInt>(size)) != 0) {
            return TextError{TextErrorCode::InvalidSize,
                             "FreeType: cannot set pixel size"};
        }
        FontMetrics font_metrics;
        font_metrics.line_height =
            static_cast<int>(impl.face->size->metrics.height >> 6);
        font_metrics.ascender =
            static_cast<int>(impl.face->size->metrics.ascender >> 6);
        font_metrics.line_height = std::max(1, font_metrics.line_height);
        font_metrics.ascender = std::max(1, font_metrics.ascender);
        impl.metrics.emplace(size, font_metrics);

        for (uint32_t codepoint : codepoints) {
            if (codepoint != '\n' && codepoint != '\r') {
                if (auto added = impl.addGlyph(size, codepoint); !added) {
                    return added.error();
                }
            }
        }
        if (options.preload_ascii) {
            for (uint32_t codepoint = 32; codepoint < 127; ++codepoint) {
                if (auto added = impl.addGlyph(size, codepoint); !added) {
                    return added.error();
                }
            }
        }
    }
    return std::move(atlas);
}

const Glyph* FontAtlas::glyph(int size, uint32_t codepoint) const {
    const auto it = impl_->glyphs.find(glyphKey(size, codepoint));
    return it == impl_->glyphs.end() ? nullptr : &it->second;
}

const FontMetrics* FontAtlas::metrics(int size) const {
    const auto it = impl_->metrics.find(size);
    return it == impl_->metrics.end() ? nullptr : &it->second;
}

bool FontAtlas::hasSize(int size) const noexcept {
    return impl_->metrics.find(size) != impl_->metrics.end();
}

int FontAtlas::nearestSize(int size) const noexcept {
    if (impl_->metrics.empty()) {
        return size;
    }
    int nearest = size;
    int best = -1;
    for (const auto& entry : impl_->metrics) {
        const int candidate = entry.first;
        const int distance =
            candidate > size ? candidate - size : size - candidate;
        if (best < 0 || distance < best ||
            (distance == best && candidate > nearest)) {
            nearest = candidate;
            best = distance;
        }
    }
    return nearest;
}

bool FontAtlas::hasGlyph(int size, uint32_t codepoint) const noexcept {
    return impl_->glyphs.find(glyphKey(size, codepoint)) != impl_->glyphs.end();
}

const std::vector<std::byte>& FontAtlas::pixels() const noexcept {
    return impl_->pixels;
}

uint32_t FontAtlas::width() const noexcept { return impl_->atlas_width; }

uint32_t FontAtlas::height() const noexcept { return impl_->atlas_height; }

const glm::vec2& FontAtlas::solidUv() const noexcept {
    return impl_->solid_uv;
}

struct TextRenderer::Impl {
    Expected<void, TextError> upload(
        loom::Renderer& renderer, const std::vector<TextVertex>& vertices,
        std::vector<DrawRange> ranges);

    loom::TextureOwner texture;
    loom::MaterialOwner material;
    loom::BufferOwner vertex_buffer;
    loom::VertexLayout layout{
        .stride = static_cast<uint32_t>(sizeof(TextVertex)),
        .attributes = {
            {0, loom::VertexFormat::FLOAT2,
             static_cast<uint32_t>(offsetof(TextVertex, position))},
            {1, loom::VertexFormat::FLOAT2,
             static_cast<uint32_t>(offsetof(TextVertex, uv))},
            {2, loom::VertexFormat::FLOAT4,
             static_cast<uint32_t>(offsetof(TextVertex, color))},
        },
    };
    uint32_t max_vertices = 65536;
    std::vector<DrawRange> ranges;
};

Expected<void, TextError> TextRenderer::Impl::upload(
    loom::Renderer& renderer, const std::vector<TextVertex>& vertices,
    std::vector<DrawRange> new_ranges) {
    if (vertices.size() > max_vertices) {
        return TextError{TextErrorCode::TextTooLong,
                         "text is too long for the vertex buffer"};
    }
    if (!vertices.empty()) {
        const std::span<const TextVertex> span(vertices);
        if (auto updated = renderer.updateBuffer(
                vertex_buffer.view(), std::as_bytes(span));
            !updated) {
            return TextError{TextErrorCode::BufferUpdateFailed,
                             updated.error().message};
        }
    }
    ranges = std::move(new_ranges);
    return {};
}

TextRenderer::TextRenderer() : impl_(std::make_unique<Impl>()) {}
TextRenderer::~TextRenderer() = default;
TextRenderer::TextRenderer(TextRenderer&&) noexcept = default;
TextRenderer& TextRenderer::operator=(TextRenderer&&) noexcept = default;

Expected<TextRenderer, TextError> TextRenderer::create(
    loom::Renderer& renderer, const FontAtlas& atlas,
    const TextRendererOptions& options) {
    if (atlas.width() == 0 || atlas.height() == 0 ||
        atlas.pixels().empty()) {
        return TextError{TextErrorCode::InvalidAtlasSize,
                         "text renderer requires a loaded font atlas"};
    }
    if (options.max_vertices == 0) {
        return TextError{TextErrorCode::InvalidMaxVertices,
                         "TextRendererOptions::max_vertices must be > 0"};
    }

    TextRenderer text;
    text.impl_->max_vertices = options.max_vertices;

    loom::TextureDesc atlas_desc;
    atlas_desc.format = loom::TextureFormat::R8_UNORM;
    atlas_desc.width = atlas.width();
    atlas_desc.height = atlas.height();
    auto texture = renderer.createTexture(
        atlas_desc, std::span<const std::byte>(atlas.pixels()));
    if (!texture) {
        return TextError{TextErrorCode::TextureCreationFailed,
                         texture.error().message};
    }
    text.impl_->texture = std::move(*texture);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = options.shader_dir + "/" + options.vertex_shader,
        .fragment_shader =
            options.shader_dir + "/" + options.fragment_shader,
        .image_views = {{0, 1, options.sampler}},
        .depth_test = false,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        const TextErrorCode code =
            material.error().code == loom::Error::Code::ShaderFileNotFound
                ? TextErrorCode::ShaderNotFound
                : TextErrorCode::MaterialCreationFailed;
        return TextError{code, material.error().message};
    }
    text.impl_->material = std::move(*material);

    if (auto bound = text.impl_->material.get()->setTexture(
            0, text.impl_->texture.view());
        !bound) {
        return TextError{TextErrorCode::TextureBindingFailed,
                         bound.error().message};
    }

    auto buffer = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = text.impl_->max_vertices * sizeof(TextVertex),
    });
    if (!buffer) {
        return TextError{TextErrorCode::BufferCreationFailed,
                         buffer.error().message};
    }
    text.impl_->vertex_buffer = std::move(*buffer);
    return std::move(text);
}

Expected<TextUpdateStats, TextError> TextRenderer::update(
    loom::Renderer& renderer, const FontAtlas& atlas,
    std::span<const TextLine> lines, uint32_t width, uint32_t height,
    const TextLayoutOptions& layout) {
    std::vector<TextVertex> vertices;
    const TextLayoutResult resolved =
        TextLayout::build(atlas, lines, width, height, layout);
    TextMeshBuilder::build(atlas, resolved, width, height, vertices);

    TextUpdateStats stats;
    stats.vertex_count = static_cast<uint32_t>(vertices.size());
    stats.missing_glyphs = resolved.missing_glyphs;
    stats.unknown_sizes = resolved.unknown_sizes;
    stats.invalid_utf8 = resolved.invalid_utf8;
    stats.draw_ranges = vertices.empty() ? 0u : 1u;

    std::vector<DrawRange> ranges;
    if (!vertices.empty()) {
        ranges.push_back({0, static_cast<uint32_t>(vertices.size())});
    }
    if (auto uploaded = impl_->upload(renderer, vertices, std::move(ranges));
        !uploaded) {
        return uploaded.error();
    }
    return stats;
}

Expected<TextUpdateStats, TextError> TextRenderer::updateBlocks(
    loom::Renderer& renderer, const FontAtlas& atlas,
    std::span<const TextBlock> blocks, uint32_t width, uint32_t height) {
    std::vector<TextVertex> vertices;
    std::vector<DrawRange> ranges;
    TextUpdateStats stats;
    for (const TextBlock& block : blocks) {
        std::vector<TextVertex> block_vertices;
        const TextLayoutResult resolved = TextLayout::build(
            atlas, block.lines, width, height, block.layout);
        TextMeshBuilder::build(atlas, resolved, width, height,
                               block_vertices);
        stats.missing_glyphs += resolved.missing_glyphs;
        stats.unknown_sizes += resolved.unknown_sizes;
        stats.invalid_utf8 += resolved.invalid_utf8;
        if (block_vertices.empty()) {
            continue;
        }
        const uint32_t first = static_cast<uint32_t>(vertices.size());
        vertices.insert(vertices.end(), block_vertices.begin(),
                        block_vertices.end());
        ranges.push_back(
            {first, static_cast<uint32_t>(block_vertices.size())});
    }
    stats.vertex_count = static_cast<uint32_t>(vertices.size());
    stats.draw_ranges = static_cast<uint32_t>(ranges.size());

    if (auto uploaded = impl_->upload(renderer, vertices, std::move(ranges));
        !uploaded) {
        return uploaded.error();
    }
    return stats;
}

void TextRenderer::draw(loom::CommandBuffer& command_buffer) const {
    if (impl_->ranges.empty()) {
        return;
    }
    command_buffer.bindVertexBuffer(0, impl_->vertex_buffer.view());
    command_buffer.bindMaterial(impl_->material.view(), impl_->layout);
    for (const DrawRange& range : impl_->ranges) {
        command_buffer.draw(range.count, 1, range.first);
    }
}

namespace {

std::vector<std::string> splitLines(std::string_view text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        const size_t end = text.find('\n', start);
        std::string_view line =
            end == std::string_view::npos ? text.substr(start)
                                          : text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        lines.emplace_back(line);
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return lines;
}

TextBlock makeBlock(const TextDraw& text) {
    TextBlock block;
    block.layout.align = text.align;
    block.layout.vertical_align = text.vertical_align;
    block.layout.x = text.position.x;
    block.layout.y = text.position.y;
    block.layout.background = text.background;
    block.layout.background_color = text.background_color;
    block.layout.padding = text.padding;
    block.layout.line_gap = text.line_gap;
    block.layout.wrap_width = text.wrap_width;
    block.layout.word_wrap = text.word_wrap;
    for (std::string& line : splitLines(text.text)) {
        block.lines.push_back(
            {std::move(line), text.size, text.color, text.style});
    }
    return block;
}

}  // namespace

struct TextPainter::Impl {
    TextRenderer renderer;
    const Font* font = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<TextBlock> blocks;
};

TextPainter::TextPainter() = default;
TextPainter::~TextPainter() = default;
TextPainter::TextPainter(TextPainter&&) noexcept = default;
TextPainter& TextPainter::operator=(TextPainter&&) noexcept = default;

Expected<TextPainter, TextError> TextPainter::create(
    loom::Renderer& renderer, const Font& font,
    const TextRendererOptions& options) {
    auto created = TextRenderer::create(renderer, font, options);
    if (!created) {
        return created.error();
    }
    TextPainter painter;
    painter.impl_ = std::make_unique<Impl>();
    painter.impl_->renderer = std::move(*created);
    painter.impl_->font = &font;
    return painter;
}

void TextPainter::begin(uint32_t width, uint32_t height) {
    if (!impl_) {
        impl_ = std::make_unique<Impl>();
    }
    impl_->width = width;
    impl_->height = height;
    impl_->blocks.clear();
}

void TextPainter::draw(const TextDraw& text) {
    if (!impl_ || text.text.empty()) {
        return;
    }
    impl_->blocks.push_back(makeBlock(text));
}

TextMetrics TextPainter::measure(const TextDraw& text) const {
    if (!impl_ || impl_->font == nullptr || impl_->width == 0 ||
        impl_->height == 0) {
        return {};
    }
    const TextBlock block = makeBlock(text);
    return TextLayout::measure(*impl_->font, block.lines, impl_->width,
                               impl_->height, block.layout);
}

Expected<TextUpdateStats, TextError> TextPainter::end(
    loom::Renderer& renderer) {
    if (!impl_ || impl_->font == nullptr) {
        return TextError{TextErrorCode::NotInitialized,
                         "TextPainter has no font"};
    }
    return impl_->renderer.updateBlocks(renderer, *impl_->font, impl_->blocks,
                                        impl_->width, impl_->height);
}

void TextPainter::render(loom::CommandBuffer& command_buffer) const {
    if (impl_) {
        impl_->renderer.draw(command_buffer);
    }
}

}  // namespace loom::text
