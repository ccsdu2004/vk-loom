#include <loom_ext/text/Text.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace loom::text {
namespace {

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

float lineLeft(TextAlign align, float width, float text_width, float x) {
    switch (align) {
        case TextAlign::Center:
            return (width - text_width) * 0.5f + x;
        case TextAlign::Left:
            return x;
        case TextAlign::Right:
            return width - text_width - x;
    }
    return x;
}

std::vector<std::vector<uint32_t>> wrapCodepoints(
    const FontAtlas& atlas, int size,
    const std::vector<uint32_t>& codepoints, float max_width,
    bool word_wrap) {
    if (max_width <= 0.0f) {
        return {codepoints};
    }

    std::vector<std::vector<uint32_t>> result;
    size_t start = 0;
    while (start < codepoints.size()) {
        float width = 0.0f;
        size_t last_space = std::numeric_limits<size_t>::max();
        size_t index = start;
        for (; index < codepoints.size(); ++index) {
            const Glyph* glyph = atlas.glyph(size, codepoints[index]);
            const float advance =
                glyph != nullptr ? static_cast<float>(glyph->advance) : 0.0f;
            if (width + advance > max_width && index > start) {
                break;
            }
            if (codepoints[index] == static_cast<uint32_t>(' ')) {
                last_space = index;
            }
            width += advance;
        }

        size_t end = index;
        if (index < codepoints.size() && word_wrap &&
            last_space != std::numeric_limits<size_t>::max() &&
            last_space > start) {
            end = last_space;
        }
        if (end <= start) {
            end = std::min(codepoints.size(), start + 1);
        }
        result.emplace_back(codepoints.begin() + static_cast<ptrdiff_t>(start),
                            codepoints.begin() + static_cast<ptrdiff_t>(end));
        start = end;
        if (word_wrap) {
            while (start < codepoints.size() &&
                   codepoints[start] == static_cast<uint32_t>(' ')) {
                ++start;
            }
        }
    }
    if (result.empty()) {
        result.emplace_back();
    }
    return result;
}

float codepointWidth(const FontAtlas& atlas, int size,
                     const std::vector<uint32_t>& codepoints) {
    float width = 0.0f;
    for (const uint32_t codepoint : codepoints) {
        if (const Glyph* glyph = atlas.glyph(size, codepoint)) {
            width += static_cast<float>(glyph->advance);
        }
    }
    return width;
}

}  // namespace

TextLayoutResult TextLayout::build(const FontAtlas& atlas,
                                   std::span<const TextLine> lines,
                                   uint32_t width, uint32_t height,
                                   const TextLayoutOptions& options) {
    TextLayoutResult result;
    result.options = options;
    if (width == 0 || height == 0) {
        return result;
    }

    for (const TextLine& line : lines) {
        const Utf8DecodeResult decoded = decodeUtf8Result(line.text);
        result.invalid_utf8 += decoded.invalid_sequences;
        const FontMetrics* metrics = atlas.metrics(line.size);
        if (metrics == nullptr) {
            ++result.unknown_sizes;
            continue;
        }
        for (const uint32_t codepoint : decoded.codepoints) {
            if (atlas.glyph(line.size, codepoint) == nullptr) {
                ++result.missing_glyphs;
            }
        }
        const auto wrapped = wrapCodepoints(
            atlas, line.size, decoded.codepoints, options.wrap_width,
            options.word_wrap);
        for (const auto& segment : wrapped) {
            TextLineLayout segment_info;
            segment_info.line = &line;
            segment_info.codepoints = segment;
            segment_info.metrics = metrics;
            segment_info.text_width =
                codepointWidth(atlas, line.size, segment);
            result.total_height += static_cast<float>(metrics->line_height);
            result.max_width =
                std::max(result.max_width, segment_info.text_width);
            result.lines.push_back(std::move(segment_info));
        }
    }
    if (result.lines.empty()) {
        return result;
    }
    result.total_height += options.line_gap *
                           static_cast<float>(result.lines.size() - 1);

    result.block_left = lineLeft(options.align, static_cast<float>(width),
                                 result.max_width, options.x);
    switch (options.vertical_align) {
        case TextVerticalAlign::Top:
            result.block_top = options.y;
            break;
        case TextVerticalAlign::Center:
            result.block_top =
                (static_cast<float>(height) - result.total_height) * 0.5f +
                options.y;
            break;
        case TextVerticalAlign::Bottom:
            result.block_top = static_cast<float>(height) -
                               result.total_height + options.y;
            break;
    }

    float line_top = result.block_top;
    for (TextLineLayout& info : result.lines) {
        info.baseline = line_top + static_cast<float>(info.metrics->ascender);
        info.line_start_x = lineLeft(
            options.align, static_cast<float>(width), info.text_width,
            options.x);
        line_top += static_cast<float>(info.metrics->line_height) +
                    options.line_gap;
    }
    return result;
}

TextMetrics TextLayout::measure(const FontAtlas& atlas,
                                std::span<const TextLine> lines,
                                uint32_t width, uint32_t height,
                                const TextLayoutOptions& options) {
    const TextLayoutResult result =
        build(atlas, lines, width, height, options);
    return TextMetrics{result.max_width, result.total_height};
}

void TextMeshBuilder::build(const FontAtlas& atlas,
                            const TextLayoutResult& layout, uint32_t width,
                            uint32_t height,
                            std::vector<TextVertex>& vertices) {
    vertices.clear();
    if (width == 0 || height == 0 || layout.lines.empty()) {
        return;
    }

    const TextLayoutOptions& options = layout.options;
    if (options.background) {
        appendQuad(vertices, layout.block_left - options.padding,
                   layout.block_top - options.padding,
                   layout.block_left + layout.max_width + options.padding,
                   layout.block_top + layout.total_height + options.padding,
                   atlas.solidUv(), atlas.solidUv(),
                   options.background_color, width, height);
    }

    for (const TextLineLayout& info : layout.lines) {
        if (info.line == nullptr || info.metrics == nullptr) {
            continue;
        }
        const TextStyle& style = info.line->style;
        float pen_x = info.line_start_x;

        const float bold_offset =
            style.bold
                ? std::max(0.7f,
                           static_cast<float>(info.line->size) * 0.018f)
                : 0.0f;
        const float italic_shear = style.italic ? 0.22f : 0.0f;

        const auto emitGlyph = [&](const Glyph& glyph, float dx, float dy) {
            const float x0 = pen_x + static_cast<float>(glyph.bearing_x) + dx;
            const float y0 =
                info.baseline - static_cast<float>(glyph.bearing_y) + dy;
            const float x1 = x0 + static_cast<float>(glyph.width);
            const float y1 = y0 + static_cast<float>(glyph.height);
            const float top_shift = (info.baseline - y0) * italic_shear;
            const float bottom_shift = (info.baseline - y1) * italic_shear;
            appendTexturedQuad(
                vertices, toNdc(x0 + top_shift, y0, width, height),
                toNdc(x1 + top_shift, y0, width, height),
                toNdc(x1 + bottom_shift, y1, width, height),
                toNdc(x0 + bottom_shift, y1, width, height), glyph.uv0,
                glyph.uv1, info.line->color);
        };

        for (uint32_t codepoint : info.codepoints) {
            const Glyph* glyph = atlas.glyph(info.line->size, codepoint);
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

        const float thickness = std::max(1.0f, info.line->size / 16.0f);
        if (style.underline) {
            const float y =
                info.baseline + std::max(1.0f, info.line->size * 0.08f);
            appendQuad(vertices, info.line_start_x, y, pen_x, y + thickness,
                       atlas.solidUv(), atlas.solidUv(), info.line->color, width,
                       height);
        }
        if (style.strikethrough) {
            const float y = info.baseline - info.line->size * 0.32f;
            appendQuad(vertices, info.line_start_x, y, pen_x, y + thickness,
                       atlas.solidUv(), atlas.solidUv(), info.line->color, width,
                       height);
        }
    }
}

}  // namespace loom::text
