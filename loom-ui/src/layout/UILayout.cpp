#include <loom_ext/ui/layout/UILayout.h>
#include <loom_ext/ui/layout/UIBox.h>

#include <map>

namespace loom::ui
{

struct UILayout::Impl
{
    float spacing_ = 6.0f;
    std::map<const UIWidget*, std::unique_ptr<LayoutInfo>> infoMap_;
    bool fill_ = false;
    bool modal_ = false;

    std::vector<std::shared_ptr<UIWidget>> ownedChildren_;
    mutable std::vector<UIWidget*> childCache_;
    mutable bool childCacheDirty_ = false;

    /// Set by requestRelayout(); consumed (one relayout pass) in update().
    bool relayoutPending_ = false;

    /// Reentry guard for relayout() (UIBox pattern, now centralized).
    bool relayouting_ = false;

    /// Rebuild the raw-pointer cache from ownedChildren_.
    void rebuildChildCache() const
    {
        childCache_.clear();
        childCache_.reserve(ownedChildren_.size());
        for (auto& child : ownedChildren_)
            childCache_.push_back(child.get());
        childCacheDirty_ = false;
    }
};

UILayout::UILayout(float spacing)
    : impl_(std::make_unique<Impl>())
{
    impl_->spacing_ = spacing;
}

UILayout::UILayout(WidgetType type, float spacing)
    : UIWidget(type)
    , impl_(std::make_unique<Impl>())
{
    impl_->spacing_ = spacing;
}

UILayout::~UILayout()
{
    // Detach surviving children before ownedChildren_ releases them, so an
    // external shared_ptr holder does not keep a dangling parent_.
    // The same cleanup is done by removeChild() on the explicit-remove path.
    for (auto& child : impl_->ownedChildren_)
        child->setParent(nullptr);
}

float UILayout::spacing() const noexcept
{
    return impl_->spacing_;
}

void UILayout::setSpacing(float s)
{
    impl_->spacing_ = s;
    requestRelayout();
}

void UILayout::requestRelayout()
{
    impl_->relayoutPending_ = true;
}

// -- Tree management -------------------------------------------------

const std::vector<UIWidget*>& UILayout::children() const noexcept
{
    if (impl_->childCacheDirty_)
        impl_->rebuildChildCache();
    return impl_->childCache_;
}

std::shared_ptr<UIWidget> UILayout::removeChild(UIWidget& child)
{
    // Drop the layout hints owned by this layout (no-op for non-direct
    // children; the owning nested layout cleans up during recursion).
    impl_->infoMap_.erase(&child);

    // Check direct children first
    for (auto it = impl_->ownedChildren_.begin();
         it != impl_->ownedChildren_.end(); ++it)
    {
        if (it->get() == &child)
        {
            auto removed = std::move(*it);
            removed->setParent(nullptr);
            impl_->ownedChildren_.erase(it);
            impl_->childCacheDirty_ = true;
            onWidgetRemoved(*removed);
            return removed;
        }
    }
    // Recurse into layout children
    for (auto& c : impl_->ownedChildren_)
    {
        if (auto* layout = dynamic_cast<UILayout*>(c.get()))
        {
            auto found = layout->removeChild(child);
            if (found)
            {
                impl_->childCacheDirty_ = true;
                return found;
            }
        }
    }
    return nullptr;
}

void UILayout::bringToFront(UIWidget& child)
{
    for (auto it = impl_->ownedChildren_.begin();
         it != impl_->ownedChildren_.end(); ++it)
    {
        if (it->get() == &child)
        {
            auto owned = std::move(*it);
            impl_->ownedChildren_.erase(it);
            impl_->ownedChildren_.push_back(std::move(owned));
            impl_->childCacheDirty_ = true;
            return;
        }
    }
}

// -- Adoption ---------------------------------------------------------

UIWidget& UILayout::addWidget(std::shared_ptr<UIWidget> child, const LayoutInfo* info)
{
    auto& ref = *child;
    adoptChild(std::move(child));
    if (info)
        impl_->infoMap_[&ref] = info->clone();
    return ref;
}

const LayoutInfo* UILayout::layoutInfo(const UIWidget* child) const
{
    auto it = impl_->infoMap_.find(child);
    return it != impl_->infoMap_.end() ? it->second.get() : nullptr;
}

void UILayout::adoptChild(std::shared_ptr<UIWidget> child)
{
    child->setParent(this);
    impl_->ownedChildren_.push_back(std::move(child));
    impl_->childCacheDirty_ = true;
    onWidgetAdded(*impl_->ownedChildren_.back());
}

void UILayout::assignPixels(UIWidget& widget, Vec2 size)
{
    widget.applyAssignedSize(size);
}

void UILayout::applyAssignedSize(Vec2 size)
{
    auto old = UIWidget::size();
    UIWidget::applyAssignedSize(size);
    if (UIWidget::size() != old)
        requestRelayout();
}

// -- Auto-size (RP-16 shared tail) ----------------------------------------

void UILayout::autoSizeSelf(Vec2 target, bool keepWidth, bool keepHeight)
{
    // A parent box assigns this layout's pixels -- honour it, don't
    // self-size. Root layouts (or layouts under a non-box parent) adopt
    // the computed content extent on the axes they do not own themselves.
    if (dynamic_cast<UIBox*>(parent()))
        return;
    Vec2 cur = size();
    Vec2 next{keepWidth ? cur.x : target.x,
                      keepHeight ? cur.y : target.y};
    if (next != cur)
        assignPixels(*this, next);
}

// -- Fill -------------------------------------------------------------

void UILayout::setFill(bool fill)
{
    impl_->fill_ = fill;
}

bool UILayout::fill() const noexcept
{
    return impl_->fill_;
}

// -- Modal ------------------------------------------------------------

void UILayout::setModal(bool modal)
{
    impl_->modal_ = modal;
}

bool UILayout::isModal() const noexcept
{
    return impl_->modal_;
}

// -- Geometry changes trigger relayout ---------------------------------

void UILayout::setSize(Vec2 size)
{
    // No geometry change ?nothing to re-layout. Without this guard a
    // reentrant setSize (e.g. a UIBox auto-sizing itself at the end of
    // relayout()) would re-enter the virtual relayout() forever.
    if (size == UIWidget::size())
        return;
    UIWidget::setSize(size);
    requestRelayout();
}

void UILayout::setPadding(Vec2 padding)
{
    UIWidget::setPadding(padding);
    requestRelayout();
}

// -- Default draw / update / event ------------------------------------

bool UILayout::processEvent(const Event& event)
{
    if (!isVisible() || !isEnabled())
        return false;

    // For modal layouts, only dispatch to children when the pointer is
    // inside this layout's bounds.  Clicks outside the dialog are
    // swallowed (return true below) without ever reaching overflowing
    // children or sibling layers ?the classic "modal capture"
    // behaviour that prevents accidental click-through.
    bool dispatchToChildren = true;
    if (impl_->modal_)
    {
        Vec2 pt;
        bool hasPoint = false;
        if (const auto* ev = event.getIf<Event::MouseButtonPressed>(); ev)
        {
            pt = Vec2(static_cast<float>(ev->position.x),
                              static_cast<float>(ev->position.y));
            hasPoint = true;
        }
        else if (const auto* ev = event.getIf<Event::MouseButtonReleased>(); ev)
        {
            pt = Vec2(static_cast<float>(ev->position.x),
                              static_cast<float>(ev->position.y));
            hasPoint = true;
        }
        else if (const auto* ev = event.getIf<Event::MouseMoved>(); ev)
        {
            pt = Vec2(static_cast<float>(ev->position.x),
                              static_cast<float>(ev->position.y));
            hasPoint = true;
        }
        if (hasPoint && !contains(pt))
            dispatchToChildren = false;
    }

    if (dispatchToChildren)
    {
        // Children first (reverse iteration ?front-most gets first crack)
        const auto& kids = children();
        for (auto it = kids.rbegin(); it != kids.rend(); ++it)
        {
            if ((*it)->processEvent(event))
                return true;
        }
    }

    // Only chrome-bearing panels block clicks on their own body; plain
    // containers (boxes, the right-side HUD column ?opaque or not) never
    // block ?otherwise the column's base processEvent consumes the press
    // and the minimap pan (handled by the InputHandler after the HUD)
    // never fires.
    // P1: plain containers do not consume the event themselves; panel
    // chrome (UIPanel) overrides this in P3.
    bool handled = false;

    // Modal layouts (e.g. the battle briefing dialog) consume every
    // event even when nothing handled it, so clicks cannot reach the
    // game underneath while the dialog is open.
    if (impl_->modal_)
        return true;

    return handled;
}

void UILayout::update(float dt)
{
    UIWidget::update(dt);
    // Index-based loop: a child's update may remove or replace siblings
    // (e.g. a panel rebuilding its content via setContent/removeChild).
    // Range-for iterators would then dereference destroyed children ?
    // updating a freed widget (use-after-free inside its style access).
    // Re-fetch by index each step so vector shifts/reallocations are safe.
    for (std::size_t i = 0; i < impl_->ownedChildren_.size(); ++i)
    {
        impl_->ownedChildren_[i]->update(dt);
        if (impl_->ownedChildren_[i]->isLayoutDirty())
        {
            onChildResized();
            impl_->ownedChildren_[i]->clearLayoutDirty();
        }
    }
    clearLayoutDirty();

    // One deferred relayout pass per frame: layout-affecting mutations
    // made during this update (or since the last one) are coalesced here.
    // Children have already updated, so their sizes and dirty flags are
    // current when relayout() reads them.
    if (impl_->relayoutPending_)
    {
        impl_->relayoutPending_ = false;
        relayout();
    }
}

void UILayout::relayout()
{
    if (impl_->relayouting_)
        return;
    impl_->relayouting_ = true;
    doRelayout();
    impl_->relayouting_ = false;
}

UIWidget* UILayout::hitTest(Vec2 point) const
{
    if (!isVisible())
        return nullptr;

    // Children first (front-most = last added = highest z-order),
    // mirroring processEvent's routing order.
    const auto& kids = children();
    for (auto it = kids.rbegin(); it != kids.rend(); ++it)
    {
        if (auto* found = (*it)->hitTest(point))
            return found;
    }
    return contains(point) ? const_cast<UILayout*>(this) : nullptr;
}

void UILayout::draw(RenderTarget& target, RenderStates states) const
{
    // Base fill first (if drawBackground() is true), then children.
    UIWidget::draw(target, states);
    // Children honour their own visibility ?UIManager only checks the
    // top-level roots, so hidden child widgets (e.g. the end-turn button
    // during AI turns) would otherwise keep rendering.
    for (const auto& child : children())
        if (child->isVisible())
            child->draw(target, states);
}

} // namespace loom::ui
