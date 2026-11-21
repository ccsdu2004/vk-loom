#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/layout/UILayout.h>
#include <loom_ext/ui/layout/UIDock.h>       // for HAnchor / VAnchor

#include <memory>

namespace loom::ui
{

/// Absolute + relative mixed layout: children are positioned either at an
/// absolute offset within the content area (anchor == nullptr) or
/// relative to another child's edge (e.g. "right of A, 8px apart").
///
/// Chains work naturally: resolving in insertion order means a child can
/// anchor to an earlier sibling. Anchoring to a LATER sibling falls back
/// to the anchor's current position and converges over a few frames;
/// anchors outside this layout degrade to absolute positioning.
///
/// The layout never overrides child sizes -- children keep whatever size
/// they were given. naturalSize() is the union of child rects + padding.
class LOOM_UI_API UIRelativeLayout : public UILayout
{
public:
    /// Per-child positioning hint.
    struct Hint : LayoutInfo
    {
        /// The sibling this child is positioned against; nullptr = the
        /// content area origin (absolute positioning).
        UIWidget* anchor = nullptr;

        /// Which edge of THIS widget is aligned (Left/Top = the widget's
        /// left/top edge touches the target edge; HCenter/VCenter =
        /// centered on it; Right/Bottom = the widget's right/bottom edge).
        HAnchor hAlign = HAnchor::Left;
        VAnchor vAlign = VAnchor::Top;

        /// Which edge of the anchor the widget aligns to.
        HAnchor targetH = HAnchor::Left;
        VAnchor targetV = VAnchor::Top;

        /// Additional offset after alignment (e.g. a gap).
        Vec2 offset{0.f, 0.f};

        Hint() = default;
        Hint(UIWidget* a, HAnchor ha, VAnchor va,
             HAnchor th, VAnchor tv, Vec2 o)
            : anchor(a), hAlign(ha), vAlign(va), targetH(th), targetV(tv), offset(o) {}

        std::unique_ptr<LayoutInfo> clone() const override
        {
            return std::make_unique<Hint>(*this);
        }
    };

    UIRelativeLayout();
    ~UIRelativeLayout() override;

    UIRelativeLayout(UIRelativeLayout&&) = delete;
    UIRelativeLayout& operator=(UIRelativeLayout&&) = delete;
    LOOM_UI_NONCOPYABLE(UIRelativeLayout);

    /// Add a child with an explicit relative hint.
    UIWidget& addWidget(std::shared_ptr<UIWidget> child, const Hint& hint);
    using UILayout::addWidget;

    // -- UIWidget / UILayout overrides ------------------------------

    Vec2 naturalSize() const override;

protected:
    void doRelayout() override;
    void onWidgetAdded(UIWidget& child) override;
    void onWidgetRemoved(UIWidget& child) override;
    void onChildResized() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
