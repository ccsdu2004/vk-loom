#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <glm/glm.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef LOOM_FREETYPE_SHADER_DIR
#define LOOM_FREETYPE_SHADER_DIR "shaders"
#endif

namespace {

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

uint64_t glyphKey(int size, uint32_t codepoint) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(size)) << 32) |
           codepoint;
}

class FontAtlas {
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
              std::string_view sample_text, std::string& error) {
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
        // A white texel lets underline / strikethrough reuse the text shader.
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
            for (uint32_t codepoint = 32; codepoint < 127; ++codepoint) {
                if (!addGlyph(size, codepoint, error)) {
                    return false;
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
        if (FT_Load_Char(face_, codepoint, FT_LOAD_RENDER) != 0) {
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
        if (pen_x_ + glyph_width + 1 > atlas_width_) {
            pen_x_ = 2;
            pen_y_ += row_height_ + 1;
            row_height_ = 0;
        }
        if (pen_y_ + glyph_height + 1 > atlas_height_) {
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

        pen_x_ += glyph_width + 1;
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
    glm::vec2  solid_uv_{0.0f};
    std::vector<std::byte> pixels_;
    std::unordered_map<int, FontMetrics> metrics_;
    std::unordered_map<uint64_t, Glyph> glyphs_;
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
                       uint32_t height, std::vector<TextVertex>& vertices) {
    vertices.clear();
    if (width == 0 || height == 0) {
        return;
    }

    struct LineInfo {
        const TextLine*        line = nullptr;
        std::vector<uint32_t>  codepoints;
        const FontMetrics*     metrics = nullptr;
        float                  text_width = 0.0f;
    };

    std::vector<LineInfo> infos;
    float total_height = 0.0f;
    constexpr float kLineGap = 10.0f;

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
        infos.push_back(std::move(info));
    }
    if (infos.empty()) {
        return;
    }
    total_height += kLineGap * static_cast<float>(infos.size() - 1);

    float line_top = (static_cast<float>(height) - total_height) * 0.5f;
    for (const LineInfo& info : infos) {
        const TextStyle& style = info.line->style;
        const FontMetrics& metrics = *info.metrics;
        const float baseline =
            line_top + static_cast<float>(metrics.ascender);
        const float line_start_x =
            (static_cast<float>(width) - info.text_width) * 0.5f;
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

        line_top += static_cast<float>(metrics.line_height) + kLineGap;
    }
}

}  // namespace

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

    const std::vector<TextLine> lines = {
        {title,
         {title_size, glm::vec4(0.95f, 0.96f, 1.0f, 1.0f), true, false,
          false, false}},
        {"中文文字渲染",
         {48, glm::vec4(1.0f, 0.58f, 0.22f, 1.0f), false, false, false,
          false}},
        {"Underline style",
         {36, glm::vec4(0.38f, 0.82f, 1.0f, 1.0f), false, false, true,
          false}},
        {"Strikethrough style",
         {36, glm::vec4(0.48f, 1.0f, 0.58f, 1.0f), false, false, false,
          true}},
        {"Bold + italic style",
         {32, glm::vec4(1.0f, 0.55f, 0.78f, 1.0f), true, true, false,
          false}},
    };

    std::vector<int> sizes = {24, 32, 36, 48, title_size};
    std::sort(sizes.begin(), sizes.end());
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());

    std::string preload_text;
    for (const TextLine& line : lines) {
        preload_text += line.text;
        preload_text += '\n';
    }

    FontAtlas atlas;
    std::string font_error;
    if (!atlas.load(font_path, std::span<const int>(sizes), preload_text,
                    font_error)) {
        std::fprintf(stderr, "%s\n", font_error.c_str());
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

    loom::TextureDesc atlas_desc;
    atlas_desc.format = loom::TextureFormat::R8_UNORM;
    atlas_desc.width = atlas.width();
    atlas_desc.height = atlas.height();
    auto texture_result = renderer.createTexture(
        atlas_desc, std::span<const std::byte>(atlas.pixels()));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto atlas_texture = std::move(*texture_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_FREETYPE_SHADER_DIR) + "/text.vert.spv",
        .fragment_shader =
            std::string(LOOM_FREETYPE_SHADER_DIR) + "/text.frag.spv",
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    if (auto bound = material.get()->setTexture(0, atlas_texture.view());
        !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    const loom::VertexLayout text_layout{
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

    constexpr uint32_t kMaxVertices = 65536;
    auto buffer_result = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = kMaxVertices * sizeof(TextVertex),
    });
    if (!buffer_result) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     buffer_result.error().message.c_str());
        return 1;
    }
    auto vertex_buffer = std::move(*buffer_result);

    uint32_t vertex_count = 0;
    renderer.graph().clear();
    renderer.graph().addPass("text", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindVertexBuffer(0, vertex_buffer.view());
                command_buffer.bindMaterial(material.view(), text_layout);
                command_buffer.draw(vertex_count);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            std::vector<TextLine> frame_lines = lines;
            frame_lines.push_back(
                {"Frame " + std::to_string(context.frameIndex()),
                 {24, glm::vec4(0.62f, 0.68f, 0.78f, 1.0f), false, false,
                  false, false}});

            std::vector<TextVertex> vertices;
            buildTextVertices(atlas, frame_lines, window.width(),
                              window.height(), vertices);
            if (vertices.size() > kMaxVertices) {
                std::fprintf(stderr, "text is too long for the vertex buffer\n");
                return false;
            }
            const std::span<const TextVertex> vertex_span(vertices);
            if (auto updated = renderer.updateBuffer(
                    vertex_buffer.view(), std::as_bytes(vertex_span));
                !updated) {
                std::fprintf(stderr, "updateBuffer failed: %s\n",
                             updated.error().message.c_str());
                return false;
            }
            vertex_count = static_cast<uint32_t>(vertices.size());
            return true;
        });
}
