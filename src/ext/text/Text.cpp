#include <loom_ext/text/Text.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cstddef>
#include <unordered_map>
#include <utility>

namespace loom::text {
namespace {

struct LineInfo {
    const TextLine*       line = nullptr;
    std::vector<uint32_t> codepoints;
    const FontMetrics*    metrics = nullptr;
    float                 text_width = 0.0f;
};

glm::vec2 toNdc(float x, float y, uint32_t width, uint32_t height) {
    return glm::vec2(2.0f * x / width - 1.0f, 2.0f * y / height - 1.0f);
}

void appendTexturedQuad(std::vector<TextVertex>& vertices,
                        const glm::vec2& p0, const glm::vec2& p1,
                        const glm::vec2& p2, const glm::vec2& p3,
                        const glm::vec2& uv0, const glm::vec2& uv1,
                        const glm::vec4& color) {
    vertices.push_back({p0, {uv0.x, uv0.y}, color});
    vertices.push_back({p1, {uv1.x, uv0.y}, color});
    vertices.push_back({p2, {uv1.x, uv1.y}, color});
    vertices.push_back({p0, {uv0.x, uv0.y}, color});
    vertices.push_back({p2, {uv1.x, uv1.y}, color});
    vertices.push_back({p3, {uv0.x, uv1.y}, color});
}

void appendQuad(std::vector<TextVertex>& vertices, float x0, float y0,
                float x1, float y1, const glm::vec2& uv0,
                const glm::vec2& uv1, const glm::vec4& color,
                uint32_t width, uint32_t height) {
    appendTexturedQuad(vertices, toNdc(x0, y0, width, height),
                       toNdc(x1, y0, width, height),
                       toNdc(x1, y1, width, height),
                       toNdc(x0, y1, width, height), uv0, uv1, color);
}

void buildTextVertices(const FontAtlas& atlas,
                       std::span<const TextLine> lines, uint32_t width,
                       uint32_t height, std::vector<TextVertex>& vertices,
                       const TextLayoutOptions& layout) {
    vertices.clear();
    if (width == 0 || height == 0) {
        return;
    }

    std::vector<LineInfo> infos;
    float total_height = 0.0f;
    float max_width = 0.0f;
    const float line_gap = layout.line_gap;

    for (const TextLine& line : lines) {
        const FontMetrics* metrics = atlas.metrics(line.style.size);
        if (metrics == nullptr) {
            continue;
        }
        LineInfo info;
        info.line = &line;
        info.codepoints = decodeUtf8(line.text);
        info.metrics = metrics;
        for (uint32_t codepoint : info.codepoints) {
            if (const Glyph* glyph = atlas.glyph(line.style.size, codepoint)) {
                info.text_width += static_cast<float>(glyph->advance);
            }
        }
        total_height += static_cast<float>(metrics->line_height);
        max_width = std::max(max_width, info.text_width);
        infos.push_back(std::move(info));
    }
    if (infos.empty()) {
        return;
    }
    total_height += line_gap * static_cast<float>(infos.size() - 1);

    float block_left = layout.x;
    switch (layout.align) {
        case TextLayoutOptions::Align::Center:
            block_left = (static_cast<float>(width) - max_width) * 0.5f;
            break;
        case TextLayoutOptions::Align::Left:
            block_left = layout.x;
            break;
        case TextLayoutOptions::Align::Right:
            block_left = static_cast<float>(width) - max_width - layout.x;
            break;
    }
    const float block_top = layout.center_vertically
                                ? (static_cast<float>(height) - total_height) *
                                      0.5f
                                : layout.y;
    if (layout.background) {
        appendQuad(vertices, block_left - layout.padding,
                   block_top - layout.padding,
                   block_left + max_width + layout.padding,
                   block_top + total_height + layout.padding,
                   atlas.solidUv(), atlas.solidUv(),
                   layout.background_color, width, height);
    }

    float line_top = block_top;
    for (const LineInfo& info : infos) {
        const TextStyle& style = info.line->style;
        const FontMetrics& metrics = *info.metrics;
        const float baseline =
            line_top + static_cast<float>(metrics.ascender);
        float line_start_x = layout.x;
        switch (layout.align) {
            case TextLayoutOptions::Align::Center:
                line_start_x =
                    (static_cast<float>(width) - info.text_width) * 0.5f;
                break;
            case TextLayoutOptions::Align::Left:
                line_start_x = layout.x;
                break;
            case TextLayoutOptions::Align::Right:
                line_start_x =
                    static_cast<float>(width) - info.text_width - layout.x;
                break;
        }
        float pen_x = line_start_x;

        const float bold_offset =
            style.bold ? std::max(0.7f, style.size * 0.018f) : 0.0f;
        const float italic_shear = style.italic ? 0.22f : 0.0f;

        const auto emitGlyph = [&](const Glyph& glyph, float dx, float dy) {
            const float x0 = pen_x + static_cast<float>(glyph.bearing_x) + dx;
            const float y0 =
                baseline - static_cast<float>(glyph.bearing_y) + dy;
            const float x1 = x0 + static_cast<float>(glyph.width);
            const float y1 = y0 + static_cast<float>(glyph.height);
            const float top_shift = (baseline - y0) * italic_shear;
            const float bottom_shift = (baseline - y1) * italic_shear;
            appendTexturedQuad(
                vertices, toNdc(x0 + top_shift, y0, width, height),
                toNdc(x1 + top_shift, y0, width, height),
                toNdc(x1 + bottom_shift, y1, width, height),
                toNdc(x0 + bottom_shift, y1, width, height), glyph.uv0,
                glyph.uv1, style.color);
        };

        for (uint32_t codepoint : info.codepoints) {
            const Glyph* glyph = atlas.glyph(style.size, codepoint);
            if (glyph == nullptr) {
                continue;
            }
            if (glyph->width > 0 && glyph->height > 0) {
                emitGlyph(*glyph, 0.0f, 0.0f);
                if (style.bold) {
                    emitGlyph(*glyph, bold_offset, 0.0f);
                }
            }
            pen_x += static_cast<float>(glyph->advance);
        }

        const float thickness = std::max(1.0f, style.size / 16.0f);
        if (style.underline) {
            const float y = baseline + std::max(1.0f, style.size * 0.08f);
            appendQuad(vertices, line_start_x, y, pen_x, y + thickness,
                       atlas.solidUv(), atlas.solidUv(), style.color, width,
                       height);
        }
        if (style.strikethrough) {
            const float y = baseline - style.size * 0.32f;
            appendQuad(vertices, line_start_x, y, pen_x, y + thickness,
                       atlas.solidUv(), atlas.solidUv(), style.color, width,
                       height);
        }

        line_top += static_cast<float>(metrics.line_height) + line_gap;
    }
}

}  // namespace

std::vector<uint32_t> decodeUtf8(std::string_view text) {
    std::vector<uint32_t> codepoints;
    for (size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        uint32_t codepoint = '?';
        size_t length = 1;
        if (lead < 0x80) {
            codepoint = lead;
        } else if ((lead & 0xE0) == 0xC0) {
            codepoint = lead & 0x1Fu;
            length = 2;
        } else if ((lead & 0xF0) == 0xE0) {
            codepoint = lead & 0x0Fu;
            length = 3;
        } else if ((lead & 0xF8) == 0xF0) {
            codepoint = lead & 0x07u;
            length = 4;
        }

        if (i + length > text.size()) {
            codepoint = '?';
            length = 1;
        } else {
            for (size_t j = 1; j < length; ++j) {
                const auto continuation =
                    static_cast<unsigned char>(text[i + j]);
                if ((continuation & 0xC0) != 0x80) {
                    codepoint = '?';
                    length = 1;
                    break;
                }
                codepoint = (codepoint << 6) | (continuation & 0x3Fu);
            }
        }
        codepoints.push_back(codepoint);
        i += length;
    }
    return codepoints;
}

struct FontAtlas::Impl {
    ~Impl() {
        if (face != nullptr) {
            FT_Done_Face(face);
        }
        if (library != nullptr) {
            FT_Done_FreeType(library);
        }
    }

    bool addGlyph(int size, uint32_t codepoint, std::string& error);

    FT_Library library = nullptr;
    FT_Face    face = nullptr;
    uint32_t   atlas_width = 0;
    uint32_t   atlas_height = 0;
    uint32_t   pen_x = 2;
    uint32_t   pen_y = 2;
    uint32_t   row_height = 0;
    GlyphRenderMode render_mode = GlyphRenderMode::Bitmap;
    glm::vec2  solid_uv{0.0f};
    std::vector<std::byte> pixels;
    std::unordered_map<int, FontMetrics> metrics;
    std::unordered_map<uint64_t, Glyph> glyphs;
};

bool FontAtlas::Impl::addGlyph(int size, uint32_t codepoint,
                               std::string& error) {
    const uint64_t key = glyphKey(size, codepoint);
    if (glyphs.find(key) != glyphs.end()) {
        return true;
    }
    FT_Int32 load_flags = FT_LOAD_RENDER;
    if (render_mode == GlyphRenderMode::Sdf) {
        load_flags |= FT_LOAD_TARGET_(FT_RENDER_MODE_SDF);
    }
    if (FT_Load_Char(face, codepoint, load_flags) != 0) {
        error = "FreeType: failed to load glyph";
        return false;
    }
    const FT_GlyphSlot slot = face->glyph;
    const FT_Bitmap& bitmap = slot->bitmap;
    if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY && bitmap.width > 0 &&
        bitmap.rows > 0) {
        error = "FreeType: only grayscale glyph bitmaps are supported";
        return false;
    }

    const uint32_t glyph_width = bitmap.width;
    const uint32_t glyph_height = bitmap.rows;
    const uint32_t gap = render_mode == GlyphRenderMode::Sdf ? 6u : 1u;
    if (pen_x + glyph_width + gap > atlas_width) {
        pen_x = 2;
        pen_y += row_height + gap;
        row_height = 0;
    }
    if (pen_y + glyph_height + gap > atlas_height) {
        error = "FreeType: glyph atlas is full";
        return false;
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
    return true;
}

FontAtlas::FontAtlas() : impl_(std::make_unique<Impl>()) {}
FontAtlas::~FontAtlas() = default;
FontAtlas::FontAtlas(FontAtlas&&) noexcept = default;
FontAtlas& FontAtlas::operator=(FontAtlas&&) noexcept = default;

bool FontAtlas::load(const std::string& path, std::span<const int> sizes,
                     std::string_view sample_text, std::string& error,
                     GlyphRenderMode render_mode, bool preload_ascii) {
    impl_->render_mode = render_mode;
    if (FT_Init_FreeType(&impl_->library) != 0) {
        error = "FreeType: failed to initialize";
        return false;
    }
    if (FT_New_Face(impl_->library, path.c_str(), 0, &impl_->face) != 0) {
        error = "FreeType: cannot open '" + path + "'";
        return false;
    }

    impl_->atlas_width = 2048;
    impl_->atlas_height = 2048;
    impl_->pixels.assign(
        static_cast<size_t>(impl_->atlas_width) * impl_->atlas_height,
        std::byte{0});
    impl_->pixels[0] = std::byte{0xFF};
    impl_->solid_uv = glm::vec2(0.5f / impl_->atlas_width,
                                0.5f / impl_->atlas_height);

    const std::vector<uint32_t> codepoints = decodeUtf8(sample_text);
    for (int size : sizes) {
        if (FT_Set_Pixel_Sizes(impl_->face, 0,
                               static_cast<FT_UInt>(size)) != 0) {
            error = "FreeType: cannot set pixel size";
            return false;
        }
        FontMetrics font_metrics;
        font_metrics.line_height =
            static_cast<int>(impl_->face->size->metrics.height >> 6);
        font_metrics.ascender =
            static_cast<int>(impl_->face->size->metrics.ascender >> 6);
        font_metrics.line_height = std::max(1, font_metrics.line_height);
        font_metrics.ascender = std::max(1, font_metrics.ascender);
        impl_->metrics.emplace(size, font_metrics);

        for (uint32_t codepoint : codepoints) {
            if (codepoint != '\n' && codepoint != '\r' &&
                !impl_->addGlyph(size, codepoint, error)) {
                return false;
            }
        }
        if (preload_ascii) {
            for (uint32_t codepoint = 32; codepoint < 127; ++codepoint) {
                if (!impl_->addGlyph(size, codepoint, error)) {
                    return false;
                }
            }
        }
    }
    return true;
}

const Glyph* FontAtlas::glyph(int size, uint32_t codepoint) const {
    const auto it = impl_->glyphs.find(glyphKey(size, codepoint));
    return it == impl_->glyphs.end() ? nullptr : &it->second;
}

const FontMetrics* FontAtlas::metrics(int size) const {
    const auto it = impl_->metrics.find(size);
    return it == impl_->metrics.end() ? nullptr : &it->second;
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
    bool upload(loom::Renderer& renderer,
                const std::vector<TextVertex>& vertices,
                std::vector<DrawRange> ranges, std::string& error);

    const FontAtlas* atlas = nullptr;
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

bool TextRenderer::Impl::upload(loom::Renderer& renderer,
                                const std::vector<TextVertex>& vertices,
                                std::vector<DrawRange> new_ranges,
                                std::string& error) {
    if (vertices.size() > max_vertices) {
        error = "text is too long for the vertex buffer";
        return false;
    }
    if (!vertices.empty()) {
        const std::span<const TextVertex> span(vertices);
        if (auto updated = renderer.updateBuffer(
                vertex_buffer.view(), std::as_bytes(span));
            !updated) {
            error = updated.error().message;
            return false;
        }
    }
    ranges = std::move(new_ranges);
    return true;
}

TextRenderer::TextRenderer() : impl_(std::make_unique<Impl>()) {}
TextRenderer::~TextRenderer() = default;
TextRenderer::TextRenderer(TextRenderer&&) noexcept = default;
TextRenderer& TextRenderer::operator=(TextRenderer&&) noexcept = default;

bool TextRenderer::initialize(loom::Renderer& renderer,
                              const FontAtlas& atlas,
                              const std::string& shader_dir,
                              std::string& error,
                              const std::string& fragment_shader) {
    impl_->atlas = &atlas;
    loom::TextureDesc atlas_desc;
    atlas_desc.format = loom::TextureFormat::R8_UNORM;
    atlas_desc.width = atlas.width();
    atlas_desc.height = atlas.height();
    auto texture = renderer.createTexture(
        atlas_desc, std::span<const std::byte>(atlas.pixels()));
    if (!texture) {
        error = texture.error().message;
        return false;
    }
    impl_->texture = std::move(*texture);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader_dir + "/text.vert.spv",
        .fragment_shader = shader_dir + "/" + fragment_shader,
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        error = material.error().message;
        return false;
    }
    impl_->material = std::move(*material);

    if (auto bound = impl_->material.get()->setTexture(
            0, impl_->texture.view());
        !bound) {
        error = bound.error().message;
        return false;
    }

    auto buffer = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = impl_->max_vertices * sizeof(TextVertex),
    });
    if (!buffer) {
        error = buffer.error().message;
        return false;
    }
    impl_->vertex_buffer = std::move(*buffer);
    return true;
}

bool TextRenderer::update(loom::Renderer& renderer,
                          std::span<const TextLine> lines, uint32_t width,
                          uint32_t height, std::string& error,
                          const TextLayoutOptions& layout) {
    if (impl_->atlas == nullptr) {
        error = "text renderer has no font atlas";
        return false;
    }
    std::vector<TextVertex> vertices;
    buildTextVertices(*impl_->atlas, lines, width, height, vertices, layout);
    std::vector<DrawRange> ranges;
    if (!vertices.empty()) {
        ranges.push_back({0, static_cast<uint32_t>(vertices.size())});
    }
    return impl_->upload(renderer, vertices, std::move(ranges), error);
}

bool TextRenderer::updateBlocks(loom::Renderer& renderer,
                                std::span<const TextBlock> blocks,
                                uint32_t width, uint32_t height,
                                std::string& error) {
    if (impl_->atlas == nullptr) {
        error = "text renderer has no font atlas";
        return false;
    }
    std::vector<TextVertex> vertices;
    std::vector<DrawRange> ranges;
    for (const TextBlock& block : blocks) {
        std::vector<TextVertex> block_vertices;
        buildTextVertices(*impl_->atlas, block.lines, width, height,
                          block_vertices, block.layout);
        if (block_vertices.empty()) {
            continue;
        }
        const uint32_t first = static_cast<uint32_t>(vertices.size());
        vertices.insert(vertices.end(), block_vertices.begin(),
                        block_vertices.end());
        ranges.push_back(
            {first, static_cast<uint32_t>(block_vertices.size())});
    }
    return impl_->upload(renderer, vertices, std::move(ranges), error);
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

}  // namespace loom::text
