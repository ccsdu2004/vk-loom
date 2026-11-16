#pragma once

#include <loom/Loom.h>

#include <loom_ext/Export.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <glm/glm.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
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

LOOM_TEXT_API inline std::vector<uint32_t> decodeUtf8(std::string_view text) {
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
    ~FontAtlas() {
        if (face_ != nullptr) {
            FT_Done_Face(face_);
        }
        if (library_ != nullptr) {
            FT_Done_FreeType(library_);
        }
    }

    bool load(const std::string& path, std::span<const int> sizes,
              std::string_view sample_text, std::string& error,
              GlyphRenderMode render_mode = GlyphRenderMode::Bitmap,
              bool preload_ascii = true) {
        render_mode_ = render_mode;
        if (FT_Init_FreeType(&library_) != 0) {
            error = "FreeType: failed to initialize";
            return false;
        }
        if (FT_New_Face(library_, path.c_str(), 0, &face_) != 0) {
            error = "FreeType: cannot open '" + path + "'";
            return false;
        }

        atlas_width_ = 2048;
        atlas_height_ = 2048;
        pixels_.assign(
            static_cast<size_t>(atlas_width_) * atlas_height_, std::byte{0});
        pixels_[0] = std::byte{0xFF};
        solid_uv_ = glm::vec2(0.5f / atlas_width_, 0.5f / atlas_height_);

        const std::vector<uint32_t> codepoints = decodeUtf8(sample_text);
        for (int size : sizes) {
            if (FT_Set_Pixel_Sizes(face_, 0,
                                   static_cast<FT_UInt>(size)) != 0) {
                error = "FreeType: cannot set pixel size";
                return false;
            }
            FontMetrics metrics;
            metrics.line_height =
                static_cast<int>(face_->size->metrics.height >> 6);
            metrics.ascender =
                static_cast<int>(face_->size->metrics.ascender >> 6);
            metrics.line_height = std::max(1, metrics.line_height);
            metrics.ascender = std::max(1, metrics.ascender);
            metrics_.emplace(size, metrics);

            for (uint32_t codepoint : codepoints) {
                if (codepoint != '\n' && codepoint != '\r' &&
                    !addGlyph(size, codepoint, error)) {
                    return false;
                }
            }
            if (preload_ascii) {
                for (uint32_t codepoint = 32; codepoint < 127; ++codepoint) {
                    if (!addGlyph(size, codepoint, error)) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    const Glyph* glyph(int size, uint32_t codepoint) const {
        const auto it = glyphs_.find(glyphKey(size, codepoint));
        return it == glyphs_.end() ? nullptr : &it->second;
    }

    const FontMetrics* metrics(int size) const {
        const auto it = metrics_.find(size);
        return it == metrics_.end() ? nullptr : &it->second;
    }

    const std::vector<std::byte>& pixels() const noexcept { return pixels_; }
    uint32_t width() const noexcept { return atlas_width_; }
    uint32_t height() const noexcept { return atlas_height_; }
    const glm::vec2& solidUv() const noexcept { return solid_uv_; }

private:
    bool addGlyph(int size, uint32_t codepoint, std::string& error) {
        const uint64_t key = glyphKey(size, codepoint);
        if (glyphs_.find(key) != glyphs_.end()) {
            return true;
        }
        FT_Int32 load_flags = FT_LOAD_RENDER;
        if (render_mode_ == GlyphRenderMode::Sdf) {
            load_flags |= FT_LOAD_TARGET_(FT_RENDER_MODE_SDF);
        }
        if (FT_Load_Char(face_, codepoint, load_flags) != 0) {
            error = "FreeType: failed to load glyph";
            return false;
        }
        const FT_GlyphSlot slot = face_->glyph;
        const FT_Bitmap& bitmap = slot->bitmap;
        if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY && bitmap.width > 0 &&
            bitmap.rows > 0) {
            error = "FreeType: only grayscale glyph bitmaps are supported";
            return false;
        }

        const uint32_t glyph_width = bitmap.width;
        const uint32_t glyph_height = bitmap.rows;
        const uint32_t gap =
            render_mode_ == GlyphRenderMode::Sdf ? 6u : 1u;
        if (pen_x_ + glyph_width + gap > atlas_width_) {
            pen_x_ = 2;
            pen_y_ += row_height_ + gap;
            row_height_ = 0;
        }
        if (pen_y_ + glyph_height + gap > atlas_height_) {
            error = "FreeType: glyph atlas is full";
            return false;
        }

        if (glyph_width > 0 && glyph_height > 0 &&
            bitmap.buffer != nullptr) {
            for (uint32_t row = 0; row < glyph_height; ++row) {
                const int source_row =
                    bitmap.pitch >= 0
                        ? static_cast<int>(row)
                        : static_cast<int>(glyph_height - 1 - row);
                const auto* source =
                    bitmap.buffer +
                    source_row * (bitmap.pitch >= 0 ? bitmap.pitch
                                                    : -bitmap.pitch);
                std::byte* destination =
                    pixels_.data() +
                    static_cast<size_t>(pen_y_ + row) * atlas_width_ +
                    pen_x_;
                for (uint32_t column = 0; column < glyph_width; ++column) {
                    destination[column] = static_cast<std::byte>(source[column]);
                }
            }
        }

        Glyph glyph;
        glyph.uv0 = glm::vec2(static_cast<float>(pen_x_) / atlas_width_,
                              static_cast<float>(pen_y_) / atlas_height_);
        glyph.uv1 = glm::vec2(
            static_cast<float>(pen_x_ + glyph_width) / atlas_width_,
            static_cast<float>(pen_y_ + glyph_height) / atlas_height_);
        glyph.width = glyph_width;
        glyph.height = glyph_height;
        glyph.bearing_x = slot->bitmap_left;
        glyph.bearing_y = slot->bitmap_top;
        glyph.advance = static_cast<int>(slot->advance.x >> 6);
        glyphs_.emplace(key, glyph);

        pen_x_ += glyph_width + gap;
        row_height_ = std::max(row_height_, glyph_height);
        return true;
    }

    FT_Library library_ = nullptr;
    FT_Face    face_ = nullptr;
    uint32_t   atlas_width_ = 0;
    uint32_t   atlas_height_ = 0;
    uint32_t   pen_x_ = 2;
    uint32_t   pen_y_ = 2;
    uint32_t   row_height_ = 0;
    GlyphRenderMode render_mode_ = GlyphRenderMode::Bitmap;
    glm::vec2  solid_uv_{0.0f};
    std::vector<std::byte> pixels_;
    std::unordered_map<int, FontMetrics> metrics_;
    std::unordered_map<uint64_t, Glyph> glyphs_;
};

inline glm::vec2 toNdc(float x, float y, uint32_t width, uint32_t height) {
    return glm::vec2(2.0f * x / width - 1.0f, 2.0f * y / height - 1.0f);
}

inline void appendTexturedQuad(std::vector<TextVertex>& vertices,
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

inline void appendQuad(std::vector<TextVertex>& vertices, float x0, float y0,
                       float x1, float y1, const glm::vec2& uv0,
                       const glm::vec2& uv1, const glm::vec4& color,
                       uint32_t width, uint32_t height) {
    appendTexturedQuad(vertices, toNdc(x0, y0, width, height),
                       toNdc(x1, y0, width, height),
                       toNdc(x1, y1, width, height),
                       toNdc(x0, y1, width, height), uv0, uv1, color);
}

inline void buildTextVertices(const FontAtlas& atlas,
                              std::span<const TextLine> lines, uint32_t width,
                              uint32_t height,
                              std::vector<TextVertex>& vertices,
                              const TextLayoutOptions& layout = {}) {
    vertices.clear();
    if (width == 0 || height == 0) {
        return;
    }

    struct LineInfo {
        const TextLine*       line = nullptr;
        std::vector<uint32_t> codepoints;
        const FontMetrics*    metrics = nullptr;
        float                 text_width = 0.0f;
    };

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
            block_left =
                static_cast<float>(width) - max_width - layout.x;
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

class LOOM_TEXT_API TextRenderer {
public:
    struct DrawRange {
        uint32_t first = 0;
        uint32_t count = 0;
    };

    bool initialize(loom::Renderer& renderer, const FontAtlas& atlas,
                    const std::string& shader_dir, std::string& error,
                    const std::string& fragment_shader = "text.frag.spv") {
        atlas_ = &atlas;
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
        texture_ = std::move(*texture);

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
        material_ = std::move(*material);

        if (auto bound = material_.get()->setTexture(0, texture_.view());
            !bound) {
            error = bound.error().message;
            return false;
        }

        auto buffer = renderer.createBuffer(loom::BufferDesc{
            .size_bytes = max_vertices_ * sizeof(TextVertex),
        });
        if (!buffer) {
            error = buffer.error().message;
            return false;
        }
        vertex_buffer_ = std::move(*buffer);
        return true;
    }

    bool update(loom::Renderer& renderer, std::span<const TextLine> lines,
                uint32_t width, uint32_t height, std::string& error,
                const TextLayoutOptions& layout = {}) {
        if (atlas_ == nullptr) {
            error = "text renderer has no font atlas";
            return false;
        }
        std::vector<TextVertex> vertices;
        buildTextVertices(*atlas_, lines, width, height, vertices, layout);
        std::vector<DrawRange> ranges;
        if (!vertices.empty()) {
            ranges.push_back(
                {0, static_cast<uint32_t>(vertices.size())});
        }
        return upload(renderer, vertices, std::move(ranges), error);
    }

    bool updateBlocks(loom::Renderer& renderer,
                      std::span<const TextBlock> blocks, uint32_t width,
                      uint32_t height, std::string& error) {
        if (atlas_ == nullptr) {
            error = "text renderer has no font atlas";
            return false;
        }
        std::vector<TextVertex> vertices;
        std::vector<DrawRange> ranges;
        for (const TextBlock& block : blocks) {
            std::vector<TextVertex> block_vertices;
            buildTextVertices(*atlas_, block.lines, width, height,
                              block_vertices, block.layout);
            if (block_vertices.empty()) {
                continue;
            }
            const uint32_t first =
                static_cast<uint32_t>(vertices.size());
            vertices.insert(vertices.end(), block_vertices.begin(),
                            block_vertices.end());
            ranges.push_back(
                {first, static_cast<uint32_t>(block_vertices.size())});
        }
        return upload(renderer, vertices, std::move(ranges), error);
    }

    void draw(loom::CommandBuffer& command_buffer) const {
        if (ranges_.empty()) {
            return;
        }
        command_buffer.bindVertexBuffer(0, vertex_buffer_.view());
        command_buffer.bindMaterial(material_.view(), layout_);
        for (const DrawRange& range : ranges_) {
            command_buffer.draw(range.count, 1, range.first);
        }
    }

private:
    bool upload(loom::Renderer& renderer,
                const std::vector<TextVertex>& vertices,
                std::vector<DrawRange> ranges, std::string& error) {
        if (vertices.size() > max_vertices_) {
            error = "text is too long for the vertex buffer";
            return false;
        }
        if (!vertices.empty()) {
            const std::span<const TextVertex> span(vertices);
            if (auto updated = renderer.updateBuffer(
                    vertex_buffer_.view(), std::as_bytes(span));
                !updated) {
                error = updated.error().message;
                return false;
            }
        }
        ranges_ = std::move(ranges);
        return true;
    }

    const FontAtlas* atlas_ = nullptr;
    loom::TextureOwner texture_;
    loom::MaterialOwner material_;
    loom::BufferOwner vertex_buffer_;
    loom::VertexLayout layout_{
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
    uint32_t max_vertices_ = 65536;
    std::vector<DrawRange> ranges_;
};

}  // namespace loom::text
