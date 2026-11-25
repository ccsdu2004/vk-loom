#include <loom_ext/ui/style/Background.h>

#include "../ColorUtil.h"

#include <algorithm>
#include <utility>

namespace loom::ui {

Background::Background(Color color) : color_(color) {}

Background::Background(std::string textureKey)
    : color_(Color::White), textureKey_(std::move(textureKey)) {}

void Background::setColor(Color c) {
    color_ = c;
    textureKey_.clear();
}

Background& Background::operator=(Color c) {
    color_ = c;
    textureKey_.clear();
    return *this;
}

Background Background::fromString(const std::string& value) {
    if (!value.empty() && value[0] == '@') {
        return Background(value);
    }
    return Background(detail::colorFromHex(value));
}

std::string Background::toString() const {
    if (isTexture()) {
        return textureKey_;
    }
    return detail::colorToHex(color_);
}

void Background::setMiddle(Rect middle) {
    if (middle.position.x <= 0.0f && middle.position.y <= 0.0f &&
        middle.size.x <= 0.0f && middle.size.y <= 0.0f) {
        middle_.reset();
    } else {
        middle_ = middle;
    }
}

std::optional<Rect> Background::resolvedMiddle() const {
    // P1 has no texture atlas registry yet; an explicit middle is honoured.
    return middle_;
}

void Background::apply(RoundedRectShape& shape) const {
    // Texture resolution lands with UiResourceRegistry in P2. Until then a
    // texture background renders with its fallback colour.
    shape.setFillColor(isTexture() ? Color::White : color_);
}

void Background::draw(RenderTarget& target, const Rect& rect,
                      RenderStates states) const {
    (void)states;
    if (!isTexture()) {
        target.fillRect(rect, color_);
        return;
    }

    Vec2 texture_size{0.0f, 0.0f};
    const TextureHandle texture = target.resolveTexture(textureKey_, &texture_size);
    if (!texture) {
        target.fillRect(rect, color_);
        return;
    }

    const std::optional<Rect> middle = resolvedMiddle();
    if (!middle || texture_size.x <= 0.0f || texture_size.y <= 0.0f) {
        target.drawTexture(rect, texture, {{0.0f, 0.0f}, {1.0f, 1.0f}},
                           Color::White);
        return;
    }

    const float tw = texture_size.x;
    const float th = texture_size.y;
    const float l = std::min(middle->position.x, tw);
    const float t = std::min(middle->position.y, th);
    const float r = std::min(middle->size.x, std::max(0.0f, tw - l));
    const float b = std::min(middle->size.y, std::max(0.0f, th - t));
    const float mid_w = std::max(0.0f, tw - l - r);
    const float mid_h = std::max(0.0f, th - t - b);
    const float stretch_w = std::max(0.0f, rect.size.x - l - r);
    const float stretch_h = std::max(0.0f, rect.size.y - t - b);

    const auto slice = [&](float src_x, float src_y, float src_w, float src_h,
                           float dst_x, float dst_y, float dst_w,
                           float dst_h) {
        if (src_w <= 0.0f || src_h <= 0.0f || dst_w <= 0.0f ||
            dst_h <= 0.0f) {
            return;
        }
        target.drawTexture(
            {{dst_x, dst_y}, {dst_w, dst_h}}, texture,
            {{src_x / tw, src_y / th}, {src_w / tw, src_h / th}},
            Color::White);
    };

    const float x0 = rect.position.x;
    const float y0 = rect.position.y;
    const float x1 = x0 + l;
    const float y1 = y0 + t;
    const float x2 = x0 + l + stretch_w;
    const float y2 = y0 + t + stretch_h;
    const float x3 = x0 + rect.size.x;
    const float y3 = y0 + rect.size.y;

    slice(0.0f, 0.0f, l, t, x0, y0, l, t);
    slice(l + mid_w, 0.0f, r, t, x2, y0, r, t);
    slice(0.0f, t + mid_h, l, b, x0, y2, l, b);
    slice(l + mid_w, t + mid_h, r, b, x2, y2, r, b);

    slice(l, 0.0f, mid_w, t, x1, y0, stretch_w, t);
    slice(l, t + mid_h, mid_w, b, x1, y2, stretch_w, b);
    slice(0.0f, t, l, mid_h, x0, y1, l, stretch_h);
    slice(l + mid_w, t, r, mid_h, x2, y1, r, stretch_h);
    slice(l, t, mid_w, mid_h, x1, y1, stretch_w, stretch_h);
}

bool Background::operator==(const Background& o) const {
    return color_ == o.color_ && textureKey_ == o.textureKey_;
}

}  // namespace loom::ui
