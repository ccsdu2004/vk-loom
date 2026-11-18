#pragma once

#include "UiTypes.h"

#include <loom/ResourceHandle.h>

#include <string_view>

namespace loom::ui {

/// Draw target abstraction consumed by UIWidget::draw(). P2 implements the
/// solid/texture/clip/transform subset on top of a loom CommandBuffer; text
/// drawing is added when the text adapter lands.
class UiPainter {
public:
    virtual ~UiPainter() = default;

    virtual Vec2 size() const noexcept { return {0.0f, 0.0f}; }

    /// Filled rectangle; `corner_radius` is in pixels.
    virtual void fillRect(const Rect& rect, Color color,
                          float corner_radius = 0.0f) {
        (void)rect;
        (void)color;
        (void)corner_radius;
    }

    /// Textured quad. `uv` uses position=uv0 and size=uv1-uv0.
    virtual void drawTexture(const Rect& rect, TextureHandle texture,
                             const Rect& uv, Color tint) {
        (void)rect;
        (void)texture;
        (void)uv;
        (void)tint;
    }

    virtual void pushClip(const Rect& rect) { (void)rect; }
    virtual void pushClipRounded(const Rect& rect, float corner_radius) {
        (void)corner_radius;
        pushClip(rect);
    }
    virtual void popClip() {}
    virtual void pushTransform(const Transform2D& transform) {
        (void)transform;
    }
    virtual void popTransform() {}

    /// Resolve a theme texture key. `size` receives the texture pixel size
    /// when non-null. Empty handle means "not registered".
    virtual TextureHandle resolveTexture(std::string_view key,
                                         Vec2* size = nullptr) const {
        (void)key;
        (void)size;
        return {};
    }

    /// P1 compatibility hook: UIWidget's default background fill. New code
    /// should call fillRect/drawTexture directly.
    virtual void draw(const RoundedRectShape& shape, RenderStates states) {
        (void)states;
        fillRect({shape.getPosition(), shape.getSize()},
                 shape.getFillColor(), shape.getCornersRadius());
    }
};

using RenderTarget = UiPainter;

}  // namespace loom::ui
