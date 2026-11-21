#include <loom_ext/ui/UIExport.h>
#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/widgets/UIWidget.h>


#include <memory>
#include <vector>

namespace loom::ui
{

/// Base layout info for per-child positioning hints.
/// Subclass this for specific layout types (e.g. UIGridLayout::Info).
struct LayoutInfo
{
    LayoutInfo() = default;
    explicit LayoutInfo(Vec2 m) : margin(m) {}

    virtual ~LayoutInfo() = default;
    virtual std::unique_ptr<LayoutInfo> clone() const = 0;

    /// Per-child external spacing: x = per-side horizontal,
    /// y = per-side vertical. Consumed by the parent layout.
    Vec2 margin{0.f, 0.f};
};

/// Widget that owns and arranges child widgets -- the widget tree and the
/// layout engine. Panels (single content) and boxes/grids/stacks all
/// derive from this; leaf widgets (UIWidget only) never do.
///
/// Holds the tree (children, adoption, removal), the container-level
/// uniform gap between siblings (spacing), per-child layout hints
/// (LayoutInfo passed to addWidget()), the fill flag, and modal event
/// blocking. Subclasses implement relayout() to arrange children;
/// setSpacing() triggers it.
class LOOM_UI_API UILayout : public UIWidget
{
public:
    explicit UILayout(float spacing = sizes::kLayoutSpacing);
    /// Layout whose widget type is not Box-derived Label default -- e.g.
    /// UIPanel resolves the Panel style, UITabWidget/UITreeWidget their
    /// own styles (RP-12).
    UILayout(WidgetType type, float spacing);
    ~UILayout() override;

    LOOM_UI_NONCOPYABLE(UILayout);
    UILayout(UILayout&&) = delete;
    UILayout& operator=(UILayout&&) = delete;

    /// Uniform gap between children along the layout's main axis.
    float spacing() const noexcept;
    void setSpacing(float s);

    // -- Tree management ------------------------------------------

    /// Read-only view of direct children.
    const std::vector<UIWidget*>& children() const noexcept;

    /// Remove a descendant from the tree (searches recursively), also
    /// dropping its layout hints. Returns the removed widget (shared
    /// ownership -- it dies when the last reference is dropped), or
    /// nullptr if not found.
    std::shared_ptr<UIWidget> removeChild(UIWidget& child);

    /// Move @p child to the end of the child list (front-most): it draws
    /// and receives events above all other children. Direct children only.
    void bringToFront(UIWidget& child);

    // -- Per-child layout hints ----------------------------------

    /// Adopt a pre-constructed child, with optional per-child layout hints.
    ///
    /// Pitfall: adoption converts the child's CURRENT absolute position
    /// into a relative offset from this container's content area
    /// (UIWidget::setParent). If this container is already positioned
    /// (e.g. a parent's setPosition propagated to it), a child created at
    /// (0,0) is pinned to a NEGATIVE offset and renders at the screen
    /// origin. Either add children before the container is positioned, or
    /// call child.setPosition() afterwards to re-anchor it (UIStackLayout
    /// does this for pages).
    UIWidget& addWidget(std::shared_ptr<UIWidget> child, const LayoutInfo* info = nullptr);

    /// Retrieve layout info previously set via addWidget, or nullptr.
    const LayoutInfo* layoutInfo(const UIWidget* child) const;

    // -- Fill ----------------------------------------------------
    /// Spread leftover main-axis space between children (space-between)
    /// so short content fills a fixed-size container instead of leaving
    /// blank space at the end. Each layout engine decides how to act.
    void setFill(bool fill);
    bool fill() const noexcept;

    // -- Modal --------------------------------------------------
    /// Modal layouts consume every event after routing it to children
    /// first, so clicks cannot reach the game underneath while the
    /// dialog is open (e.g. the battle briefing dialog).
    void setModal(bool modal);
    bool isModal() const noexcept;

    // -- Geometry changes trigger relayout ------------------------

    void setSize(Vec2 size) override;
    void setPadding(Vec2 padding) override;

    // -- Default draw / update / event (traverse children) --------

    void update(float dt) override;

    /// Routes events to children first (reverse z-order), then self.
    bool processEvent(const Event& event) override;

    /// Children first (front-most = highest z-order), then self.
    UIWidget* hitTest(Vec2 point) const override;

    /// Draws all children on top of whatever this layout draws.
    /// Subclasses override to add their own background/decoration.
    void draw(RenderTarget& target, RenderStates states) const override;

    /// Re-arrange children after a layout property changed. Guarded
    /// against reentry -- a child mutation that would re-trigger the pass
    /// from inside an ongoing one is absorbed (scroll-bar value changes,
    /// auto-size feedback). The actual arrangement is the doRelayout()
    /// hook. Called from update() when a relayout is pending; may also be
    /// called directly for an immediate pass.
    void relayout();

    /// Mark the layout as needing a relayout on the next update().
    /// Layout-affecting mutators (setSpacing, setSize, setPadding, child
    /// add/remove/resize) call this instead of relayout() directly, so a
    /// burst of changes runs exactly one relayout pass per frame. Public
    /// so external layout code (e.g. the HUD after a window resize) can
    /// request a deferred pass without touching the protected members.
    void requestRelayout();

protected:
    /// Adopt an already-created child into the tree.
    void adoptChild(std::shared_ptr<UIWidget> child);

    /// Layout-engine channel: assign a widget's pixels WITHOUT touching its
    /// sizing units (the public setSize would declare the axis px-fixed).
    /// All container-driven assignments (parent->child and a layout's own
    /// auto-size) go through this so percent/flex/natural axes stay
    /// re-assignable on every relayout pass.
    static void assignPixels(UIWidget& widget, Vec2 size);

    /// Layout-engine channel override: an assigned size change must also
    /// mark this layout dirty so its own doRelayout (and, for scroll
    /// containers, the virtualizer's synchronizeRows) re-runs against the
    /// new geometry. applyAssignedSize bypasses public setSize -- which is
    /// what normally requests the deferred relayout -- so without this
    /// override a parent assigning a bigger size leaves the children laid
    /// out for the old (smaller) viewport.
    void applyAssignedSize(Vec2 size) override;

    /// Hook called after a child is adopted.
    /// Box/grid override this to trigger relayout.
    virtual void onWidgetAdded(UIWidget& child) {}

    /// Hook called after a child is removed.
    /// Box/grid override this to trigger relayout.
    virtual void onWidgetRemoved(UIWidget& child) {}

    /// Subclass hook: the actual arrangement pass, run by relayout()
    /// with reentry protection active.
    virtual void doRelayout() {}

    /// Shared tail of the box/relative doRelayout() bodies (RP-16): a
    /// layout whose pixels are NOT driven by a parent box adopts its own
    /// content extent instead of keeping a stale size. @p target is the
    /// computed extent; the axis masks let a subclass keep px-owned axes
    /// (UIBox passes per-axis ownership, UIRelativeLayout the hasFixedSize
    /// flag on both axes). assignPixels absorbs same-value writes, and the
    /// relayout reentry guard keeps the size change from re-triggering.
    /// Implemented in UILayout.cpp -- the parent-box check needs the
    /// complete UIBox type, which cannot appear in this header (UIBox
    /// derives from UILayout).
    void autoSizeSelf(Vec2 target, bool keepWidth, bool keepHeight);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
