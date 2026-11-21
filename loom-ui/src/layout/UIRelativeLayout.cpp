#include <loom_ext/ui/layout/UIRelativeLayout.h>

#include <algorithm>

namespace loom::ui
{

struct UIRelativeLayout::Impl
{
    /// X of an anchor edge (absolute).
    static float edgeX(const Rect& r, HAnchor h)
    {
        switch (h)
        {
        case HAnchor::HCenter: return r.position.x + r.size.x * 0.5f;
        case HAnchor::Right:   return r.position.x + r.size.x;
        default:               return r.position.x;
        }
    }

    /// Y of an anchor edge (absolute).
    static float edgeY(const Rect& r, VAnchor v)
    {
        switch (v)
        {
        case VAnchor::VCenter: return r.position.y + r.size.y * 0.5f;
        case VAnchor::Bottom:  return r.position.y + r.size.y;
        default:               return r.position.y;
        }
    }

    /// How much to shift the widget's left edge so its @p h edge aligns
    /// with the computed anchor point.
    static float shiftX(float width, HAnchor h)
    {
        switch (h)
        {
        case HAnchor::HCenter: return width * 0.5f;
        case HAnchor::Right:   return width;
        default:               return 0.f;
        }
    }

    static float shiftY(float height, VAnchor v)
    {
        switch (v)
        {
        case VAnchor::VCenter: return height * 0.5f;
        case VAnchor::Bottom:  return height;
        default:               return 0.f;
        }
    }
};

UIRelativeLayout::UIRelativeLayout()
    : UILayout(WidgetType::Box, 6.f)  // reuse the Box default style
    , impl_(std::make_unique<Impl>())
{
}

UIRelativeLayout::~UIRelativeLayout() = default;

UIWidget& UIRelativeLayout::addWidget(std::shared_ptr<UIWidget> child, const Hint& hint)
{
    auto& ref = UILayout::addWidget(std::move(child), &hint);
    return ref;
}

void UIRelativeLayout::onWidgetAdded(UIWidget& /*child*/)
{
    requestRelayout();
}

void UIRelativeLayout::onWidgetRemoved(UIWidget& /*child*/)
{
    requestRelayout();
}

void UIRelativeLayout::onChildResized()
{
    requestRelayout();
}

void UIRelativeLayout::doRelayout()
{
    auto cr = contentRect();

    // Resolve in insertion order: an anchor that comes earlier in the
    // child list has already been positioned this pass. Anchors that come
    // later (or live outside this layout) fall back to their current
    // position and converge over the next frames.
    for (auto* child : children())
    {
        const auto* h = dynamic_cast<const Hint*>(layoutInfo(child));
        Rect anchorRect{{cr.position.x, cr.position.y}, {0.f, 0.f}};
        if (h && h->anchor && h->anchor->parent() == this)
        {
            anchorRect = {{h->anchor->position().x, h->anchor->position().y},
                          {h->anchor->size().x, h->anchor->size().y}};
        }

        float x = Impl::edgeX(anchorRect, h ? h->targetH : HAnchor::Left);
        float y = Impl::edgeY(anchorRect, h ? h->targetV : VAnchor::Top);
        if (h)
        {
            x += h->offset.x;
            y += h->offset.y;
            auto sz = child->size();
            x -= Impl::shiftX(sz.x, h->hAlign);
            y -= Impl::shiftY(sz.y, h->vAlign);
        }

        // setPosition is relative to the parent's content area.
        child->setPosition({x - cr.position.x, y - cr.position.y});
    }

    // Root layouts auto-size to the child-rect union so children never
    // render outside the layout background (RP-16, shared tail on
    // UILayout). Converges: the size change re-runs relayout (same
    // positions, no-op assign next pass).
    autoSizeSelf(naturalSize(), hasFixedSize(), hasFixedSize());
}

Vec2 UIRelativeLayout::naturalSize() const
{
    // Union of child rects (positions are content-relative) + padding.
    float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f;
    for (auto* c : children())
    {
        auto p = c->position();
        auto s = c->size();
        minX = std::min(minX, p.x);
        minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x + s.x);
        maxY = std::max(maxY, p.y + s.y);
    }
    auto pd = padding();
    return {std::max(0.f, maxX - minX) + pd.x * 2.f,
            std::max(0.f, maxY - minY) + pd.y * 2.f};
}

} // namespace loom::ui
