#include <loom_ext/ui/UiText.h>

#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiPainter.h>

#include <loom/Renderer.h>

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <utility>
#include <vector>

namespace loom::ui {
namespace {

using Line = std::vector<std::uint32_t>;

float lineWidth(const text::FontAtlas& atlas, const Line& line, int size) {
    float width = 0.0f;
    for (std::uint32_t codepoint : line) {
        if (const text::Glyph* glyph = atlas.glyph(size, codepoint)) {
            width += static_cast<float>(glyph->advance);
        }
    }
    return width;
}

std::vector<Line> breakLines(const text::FontAtlas& atlas,
                             std::string_view text,
                             const TextRunStyle& style, float max_width,
                             TextWrap wrap) {
    const int size = atlas.nearestSize(style.size);
    std::vector<Line> lines;
    Line current;
    float current_width = 0.0f;

    const auto push_current = [&]() {
        lines.push_back(std::move(current));
        current.clear();
        current_width = 0.0f;
    };

    for (std::uint32_t codepoint : text::decodeUtf8(text)) {
        if (codepoint == '\r') {
            continue;
        }
        if (codepoint == '\n') {
            push_current();
            continue;
        }
        const text::Glyph* glyph = atlas.glyph(size, codepoint);
        const float advance =
            glyph != nullptr ? static_cast<float>(glyph->advance) : 0.0f;
        if (wrap == TextWrap::Character && max_width > 0.0f &&
            !current.empty() && current_width + advance > max_width) {
            push_current();
        }
        current.push_back(codepoint);
        current_width += advance;
    }
    if (!current.empty() || lines.empty()) {
        push_current();
    }
    return lines;
}

}  // namespace

struct UiText::Impl {
    const text::FontAtlas* atlas = nullptr;
    loom::TextureOwner texture;
    Vec2 size{0.0f, 0.0f};
    bool ready = false;
};

UiText::UiText(loom::Renderer& renderer, const text::FontAtlas& atlas)
    : impl_(std::make_unique<Impl>()) {
    impl_->atlas = &atlas;
    impl_->size = {static_cast<float>(atlas.width()),
                   static_cast<float>(atlas.height())};
    if (atlas.width() == 0 || atlas.height() == 0) {
        return;
    }
    // The shared UI shader multiplies texture RGB by the vertex colour. A
    // single-channel glyph atlas would read back as (coverage, 0, 0, 1), so
    // expand the R8 coverage into a white RGBA texture; alpha carries the
    // glyph mask and text colour survives the multiply.
    const std::vector<std::byte>& coverage = atlas.pixels();
    std::vector<std::byte> rgba(coverage.size() * 4);
    for (std::size_t i = 0; i < coverage.size(); ++i) {
        rgba[i * 4 + 0] = std::byte{0xFF};
        rgba[i * 4 + 1] = std::byte{0xFF};
        rgba[i * 4 + 2] = std::byte{0xFF};
        rgba[i * 4 + 3] = coverage[i];
    }

    loom::TextureDesc desc;
    desc.format = loom::TextureFormat::RGBA8_UNORM;
    desc.width = atlas.width();
    desc.height = atlas.height();
    auto created = renderer.createTexture(
        desc, std::span<const std::byte>(rgba));
    if (!created) {
        return;
    }
    impl_->texture = std::move(*created);
    impl_->ready = true;
}

UiText::~UiText() = default;

bool UiText::valid() const noexcept { return impl_->ready; }

TextureHandle UiText::texture() const noexcept {
    return impl_->ready ? impl_->texture.view() : TextureHandle{};
}

const text::FontAtlas* UiText::atlas() const noexcept {
    return impl_->atlas;
}

TextMetrics UiText::measure(std::string_view text,
                            const TextRunStyle& style, float max_width,
                            TextWrap wrap) const {
    if (impl_->atlas == nullptr) {
        return {};
    }
    const int size = impl_->atlas->nearestSize(style.size);
    const text::FontMetrics* metrics = impl_->atlas->metrics(size);
    if (metrics == nullptr) {
        return {};
    }
    const std::vector<Line> lines = breakLines(
        *impl_->atlas, text, style, max_width, wrap);
    float width = 0.0f;
    for (const Line& line : lines) {
        width = std::max(width, lineWidth(*impl_->atlas, line, size));
    }
    const float line_height = static_cast<float>(metrics->line_height);
    return {width, line_height * static_cast<float>(lines.size()), line_height,
            static_cast<std::uint32_t>(lines.size())};
}

void UiText::draw(UiPainter& painter, const TextDrawCommand& command) const {
    if (!impl_->ready || impl_->atlas == nullptr || command.text.empty()) {
        return;
    }
    const int size = impl_->atlas->nearestSize(command.style.size);
    const text::FontMetrics* metrics = impl_->atlas->metrics(size);
    if (metrics == nullptr) {
        return;
    }

    const std::vector<Line> lines =
        breakLines(*impl_->atlas, command.text, command.style,
                   command.wrap == TextWrap::None ? 0.0f : command.rect.size.x,
                   command.wrap);
    const float line_height = static_cast<float>(metrics->line_height);
    const TextureHandle atlas_texture = impl_->texture.view();
    const float bold_offset =
        command.style.bold ? std::max(0.6f, command.style.size * 0.02f) : 0.0f;

    float line_top = command.rect.position.y;
    for (const Line& line : lines) {
        const float width = lineWidth(*impl_->atlas, line, size);
        float pen_x = command.rect.position.x;
        switch (command.align) {
            case TextAlign::Center:
                pen_x += (command.rect.size.x - width) * 0.5f;
                break;
            case TextAlign::Right:
                pen_x += command.rect.size.x - width;
                break;
            default:
                break;
        }
        const float baseline =
            line_top + static_cast<float>(metrics->ascender);

        const auto emit_glyph = [&](const text::Glyph& glyph, float dx) {
            const float x0 =
                pen_x + static_cast<float>(glyph.bearing_x) + dx;
            const float y0 =
                baseline - static_cast<float>(glyph.bearing_y);
            const Rect destination{{std::floor(x0), std::floor(y0)},
                                   {static_cast<float>(glyph.width),
                                    static_cast<float>(glyph.height)}};
            const Rect uv{glyph.uv0,
                          {glyph.uv1.x - glyph.uv0.x,
                           glyph.uv1.y - glyph.uv0.y}};
            painter.drawTexture(destination, atlas_texture, uv,
                                command.style.color);
        };

        for (std::uint32_t codepoint : line) {
            const text::Glyph* glyph =
                impl_->atlas->glyph(size, codepoint);
            if (glyph == nullptr) {
                continue;
            }
            if (glyph->width > 0 && glyph->height > 0) {
                emit_glyph(*glyph, 0.0f);
                if (command.style.bold) {
                    emit_glyph(*glyph, bold_offset);
                }
            }
            pen_x += static_cast<float>(glyph->advance);
        }

        const float thickness = std::max(1.0f, command.style.size / 14.0f);
        if (command.style.underline) {
            const float y =
                baseline + std::max(1.0f, command.style.size * 0.08f);
            painter.fillRect(
                {{command.rect.position.x, y},
                 {width, thickness}},
                command.style.color);
        }
        if (command.style.strikethrough) {
            const float y = baseline - command.style.size * 0.32f;
            painter.fillRect(
                {{command.rect.position.x, y},
                 {width, thickness}},
                command.style.color);
        }

        line_top += line_height;
    }
}

}  // namespace loom::ui
