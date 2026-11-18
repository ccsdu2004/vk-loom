#include <loom_ext/ui/layout/UIBox.h>

namespace loom::ui
{

struct UIBox::Impl
{
    BoxOrientation orientation_;
    HAnchor childAlignment_ = HAnchor::None;
    VAnchor childVAlignment_ = VAnchor::None;

    // -- naturalSize() cache ------------------------------------
    // naturalSize() is queried every frame by parent layouts; the
    // measurement below recurses into every child (text bounds etc.).
    // Cache the result and only recompute when actual inputs change,
    // not when merely queried.
    mutable Vec2 cachedNatural_{-1.f, -1.f};
    mutable bool naturalDirty_ = true;
};

UIBox::UIBox(BoxOrientation orientation, float spacing)
    : UILayout(WidgetType::Box, spacing), impl_(std::make_unique<Impl>())
{
    impl_->orientation_ = orientation;
    // Containers lay out children; a painted fill is the exception
    // (HudBuilder opts back in with setDrawBackground(true)).
    setDrawBackground(false);
}

UIBox::~UIBox() = default;

void UIBox::setChildAlignment(HAnchor align)
{
    impl_->childAlignment_ = align;
    impl_->naturalDirty_ = true;
    requestRelayout();
}

HAnchor UIBox::childAlignment() const noexcept
{
    return impl_->childAlignment_;
}

UIWidget& UIBox::addWidget(std::shared_ptr<UIWidget> child, HAnchor ha, VAnchor va, Vec2 margin)
{
    UIBoxLayoutInfo info(ha, va, margin);
    return UILayout::addWidget(std::move(child), &info);
}

void UIBox::setChildVAnchor(VAnchor align)
{
    impl_->childVAlignment_ = align;
    impl_->naturalDirty_ = true;
    requestRelayout();
}

VAnchor UIBox::childVAnchor() const noexcept
{
    return impl_->childVAlignment_;
}

void UIBox::onWidgetAdded(UIWidget& /*child*/)
{
    impl_->naturalDirty_ = true;
    requestRelayout();
}

void UIBox::onWidgetRemoved(UIWidget& /*child*/)
{
    impl_->naturalDirty_ = true;
    requestRelayout();
}

void UIBox::onChildResized()
{
    impl_->naturalDirty_ = true;
    requestRelayout();
}

void UIBox::applyAssignedSize(Vec2 size)
{
    // Natural size of many children depends on the available cross width
    // (wrapping labels measure through naturalSizeForWidth). A size change
    // on this box can alter the outcome of the next naturalSize() call, so
    // invalidate the cached measurement.
    impl_->naturalDirty_ = true;
    UILayout::applyAssignedSize(size);
}

// =====================================================================
// Shared measurement helpers (used by both naturalSize and doRelayout)
// =====================================================================

namespace
{

struct ChildMeasure
{
    UIWidget* w;
    const UIBoxLayoutInfo* li;
    bool mainFixed;
    bool crossFixed;
    float mainOwned;
    float crossOwned;
    Vec2 ns;
    float marginMainStart{0.f};
    float marginMainEnd{0.f};
    float marginCross{0.f};
};

/// Collect visible children with unit classification, natural sizes and
/// margins.  Used by both naturalSize() and doRelayout() so the per-child
/// scanning logic lives in one place instead of drifting apart.
void collectVisibleChildren(
    bool isH,
    const UILayout& layout,
    const std::vector<UIWidget*>& allChildren,
    std::vector<ChildMeasure>& out)
{
    out.reserve(allChildren.size());
    for (auto* c : allChildren)
    {
        if (!c->isVisible())
            continue;
        ChildMeasure cm;
        cm.w = c;
        cm.li = dynamic_cast<const UIBoxLayoutInfo*>(layout.layoutInfo(c));
        const UIUnit& mu = isH ? c->widthUnit() : c->heightUnit();
        const UIUnit& cu = isH ? c->heightUnit() : c->widthUnit();
        Vec2 sz = c->size();
        cm.mainFixed = mu.type == UIUnitType::Pixels || c->hasFixedSize();
        cm.crossFixed = cu.type == UIUnitType::Pixels || c->hasFixedSize();
        cm.mainOwned = mu.type == UIUnitType::Pixels
            ? mu.value : (isH ? sz.x : sz.y);
        cm.crossOwned = cu.type == UIUnitType::Pixels
            ? cu.value : (isH ? sz.y : sz.x);
        cm.ns = c->naturalSize();
        auto mg = cm.li ? cm.li->margin : Vec2{0.f, 0.f};
        cm.marginMainStart = isH ? mg.x : mg.y;
        cm.marginMainEnd   = isH ? mg.x : mg.y;
        cm.marginCross     = isH ? mg.y * 2.f : mg.x * 2.f;
        out.push_back(std::move(cm));
    }
}

} // anonymous namespace

// =====================================================================
// naturalSize -- measure-only (no mutation)
// =====================================================================

Vec2 UIBox::naturalSize() const
{
    if (!impl_->naturalDirty_)
        return impl_->cachedNatural_;

    bool isH = (impl_->orientation_ == BoxOrientation::Horizontal);

    std::vector<ChildMeasure> visible;
    collectVisibleChildren(isH, *this, children(), visible);
    int n = static_cast<int>(visible.size());
    if (n == 0)
    {
        auto pd = padding();
        auto result = Vec2{pd.x * 2.f, pd.y * 2.f};
        impl_->cachedNatural_ = result;
        impl_->naturalDirty_ = false;
        return result;
    }

    // Phase 1: cross-axis max from natural/fixed sizes
    float maxCross = 0.f;
    for (int i = 0; i < n; ++i)
    {
        auto& cm = visible[i];
        float crossComp = cm.crossFixed ? cm.crossOwned
            : (isH ? cm.ns.y : cm.ns.x);
        float crossWithMargin = crossComp + cm.marginCross;
        if (crossWithMargin > maxCross) maxCross = crossWithMargin;
    }

    // Phase 2: accumulate main-axis sizes.  For Natural children in a VBox,
    // use naturalSizeForWidth(cross) so wrapping labels report their correct
    // multi-line height at the width they will actually be laid out with.
    // A percent-width child fills this box's resolved content width -- it
    // must NOT be measured at maxCross (the widest *unwrapped* sibling),
    // which under-reports its line count and makes an auto-fit panel clip
    // the wrapped text. selfW is 0 before the box has been sized; fall back
    // to maxCross (measure-only, content-driven) in that case.
    float selfW = size().x - padding().x * 2.f;
    float totalMain = 0.f;
    for (int i = 0; i < n; ++i)
    {
        auto& cm = visible[i];
        float mainComp;
        if (cm.mainFixed)
            mainComp = cm.mainOwned;
        else if (isH)
            mainComp = cm.ns.x;
        else
        {
            float wrapW = maxCross;
            if (selfW > 0.f
                && cm.w->widthUnit().type == UIUnitType::Percent)
                wrapW = selfW;
            mainComp = cm.w->naturalSizeForWidth(wrapW).y;
        }
        totalMain += mainComp + cm.marginMainStart + cm.marginMainEnd;
    }
    if (n > 0)
        totalMain += spacing() * (n - 1);

    auto pd = padding();
    auto result = isH
        ? Vec2{totalMain + pd.x * 2.f, maxCross + pd.y * 2.f}
        : Vec2{maxCross + pd.x * 2.f, totalMain + pd.y * 2.f};
    impl_->cachedNatural_ = result;
    impl_->naturalDirty_ = false;
    return result;
}

void UIBox::doRelayout()
{
    bool isH = (impl_->orientation_ == BoxOrientation::Horizontal);

    // Available content space
    auto avail = size();
    float availMain = (isH ? avail.x : avail.y) - padding().x * 2.f;
    float availCross = (isH ? avail.y : avail.x) - padding().y * 2.f;
    if (availMain < 0.f) availMain = 0.f;
    if (availCross < 0.f) availCross = 0.f;
    float gap = spacing();

    // Collect visible children with common classification (shared with
    // naturalSize).  A hidden widget takes no space -- e.g. an InfoPanel
    // illustration cleared via setContentImage("") must not leave a blank
    // band above the body text.
    std::vector<ChildMeasure> visible;
    collectVisibleChildren(isH, *this, children(), visible);
    int n = static_cast<int>(visible.size());
    if (n == 0)
        return;

    // -- Per-axis sizing ownership ------------------------------------
    // Each axis of each child declares its owner through the unit system:
    //   Pixels / fixedSize flag -> child-owned: layout READS the current
    //                              extent and never writes it.
    //   Percent                 -> container-resolved share of this box.
    //   Flex                    -> container-distributed remaining space
    //                              (main axis) or stretch-to-line (cross).
    //   Natural                 -> content-measured, layout-assigned.
    struct ChildInfo
    {
        float main{0.f};
        float cross{0.f};
        float flex{0.f};
        bool stretchCross{false};
        bool mainFixed{false};
        bool crossFixed{false};
        float marginMainStart{0.f};
        float marginMainEnd{0.f};
        float marginCross{0.f};
    };

    std::vector<UIWidget*> kids(n);
    std::vector<ChildInfo> info(n);

    // Phase 1a: classify + resolve independent cross sizes. The cross axis
    // must be final before Natural main measurement -- a wrapping label
    // reports its real multi-line height via naturalSizeForWidth(width).
    for (int i = 0; i < n; ++i)
    {
        auto* child = visible[i].w;
        auto& cm = visible[i];
        auto& ci = info[i];
        kids[i] = child;

        ci.mainFixed = cm.mainFixed;
        ci.crossFixed = cm.crossFixed;
        ci.marginMainStart = cm.marginMainStart;
        ci.marginMainEnd   = cm.marginMainEnd;
        ci.marginCross     = cm.marginCross;

        const UIUnit& crossUnit = isH ? child->heightUnit() : child->widthUnit();

        if (ci.crossFixed)
        {
            // Prefer the declared pixel value (works before the first
            // assignment); fall back to the live extent for the fixed
            // flag without units.
            ci.cross = crossUnit.type == UIUnitType::Pixels
                ? crossUnit.value
                : cm.crossOwned;
        }
        else
        {
            switch (crossUnit.type)
            {
            case UIUnitType::Percent:
                ci.cross = crossUnit.resolve(availCross);
                break;
            case UIUnitType::Flex:
                // Stretch: hypothetical size now, stretched to the line
                // cross size below (CSS align-items:stretch).
                ci.stretchCross = true;
                ci.cross = isH ? cm.ns.y : cm.ns.x;
                break;
            default: // Natural
                // HBox: cross axis = height; a wrapping label's height
                // depends on its width (the child's natural main extent).
                // VBox: cross axis = width; not yet resolved, use plain ns.
                ci.cross = isH
                    ? child->naturalSizeForWidth(cm.ns.x).y
                    : cm.ns.x;
                break;
            }
        }
    }

    // Line cross size from the hypothetical/resolved crosses; stretch
    // children then fill it (their margin keeps them inset).
    float maxCross = 0.f;
    for (int i = 0; i < n; ++i)
    {
        float total = info[i].cross + info[i].marginCross;
        if (total > maxCross) maxCross = total;
    }
    for (int i = 0; i < n; ++i)
    {
        if (info[i].stretchCross)
            info[i].cross = std::max(0.f, maxCross - info[i].marginCross);
    }

    // Phase 1b: main axis (Flex / Natural / explicit / owned).
    float totalKnown = 0.f;
    float totalFlex = 0.f;
    for (int i = 0; i < n; ++i)
    {
        auto* child = kids[i];
        auto& cm = visible[i];
        auto& ci = info[i];
        const UIUnit& mainUnit = isH ? child->widthUnit() : child->heightUnit();

        if (ci.mainFixed)
        {
            ci.main = mainUnit.type == UIUnitType::Pixels
                ? mainUnit.value
                : cm.mainOwned;
            totalKnown += ci.main;
        }
        else
        {
            switch (mainUnit.type)
            {
            case UIUnitType::Flex:
                ci.flex = mainUnit.value;
                totalFlex += ci.flex;
                break;
            case UIUnitType::Percent:
                ci.main = mainUnit.resolve(availMain);
                totalKnown += ci.main;
                break;
            default: // Natural
                // naturalSizeForWidth() is only meaningful when the cross
                // axis is a width (VBox); for an HBox the cross size is a
                // height, so fall back to the plain natural size.
                ci.main = isH
                    ? cm.ns.x
                    : child->naturalSizeForWidth(ci.cross).y;
                totalKnown += ci.main;
                break;
            }
        }
    }

    // -- Phase 2: distribute remaining main-axis space to Flex ----------
    if (totalFlex > 0.f)
    {
        float totalMargin = 0.f;
        for (auto& ci : info) totalMargin += ci.marginMainStart + ci.marginMainEnd;
        float remaining = availMain - totalKnown - totalMargin - (n - 1) * gap;
        if (remaining > 0.f)
        {
            for (auto& ci : info)
                if (ci.flex > 0.f)
                    ci.main = remaining * (ci.flex / totalFlex);
        }
        // Over-constrained: flex children keep their content minimum (the
        // natural measure taken above) instead of collapsing to zero; the
        // line overflows the box exactly like an over-committed fixed row.
        else
        {
            for (int i = 0; i < n; ++i)
            {
                if (info[i].flex <= 0.f)
                    continue;
                auto* child = kids[i];
                auto& cm = visible[i];
                info[i].main = isH
                    ? cm.ns.x
                    : child->naturalSizeForWidth(info[i].cross).y;
            }
        }
    }

    // -- Phase 2b: fill mode -- spread leftover main-axis space between
    //    children (space-between). Keeps fixed-size boxes (e.g. panels)
    //    with short content from leaving blank space below the rows.
    //    The flag lives on the UILayout base (setFill) so any layout
    //    can request it; only boxes act on it.
    if (fill() && n > 1)
    {
        float totalMargin = 0.f;
        for (auto& ci : info) totalMargin += ci.marginMainStart + ci.marginMainEnd;
        float leftover = availMain - totalKnown - totalMargin - (n - 1) * gap;
        if (leftover > 0.f)
            gap += leftover / (n - 1);
    }

    // -- Apply resolved pixel sizes ---------------------------------
    // Owned axes were resolved from their declaration/live extent above,
    // so writing them back is a no-op in steady state -- and initializes
    // them correctly on the first pass. assignPixels keeps the child's
    // units untouched either way.
    for (int i = 0; i < n; ++i)
    {
        auto* child = kids[i];
        assignPixels(*child, isH
            ? Vec2{info[i].main, info[i].cross}
            : Vec2{info[i].cross, info[i].main});
    }

    // -- Phase 3: position children ---------------------------------
    std::vector<float> mainPositions(n);
    float pos = 0;
    for (int i = 0; i < n; ++i)
    {
        mainPositions[i] = pos + info[i].marginMainStart;
        float childMain = info[i].main + info[i].marginMainStart + info[i].marginMainEnd;
        pos += childMain + gap;
    }

    for (int i = 0; i < n; ++i)
    {
        auto* child = kids[i];
        float mainPos = mainPositions[i];
        float crossPos = 0;

        if (isH)
        {
            // HBox cross-axis = vertical (per-child VAnchor, fallback to global)
            auto* li = dynamic_cast<const UIBoxLayoutInfo*>(this->layoutInfo(child));
            auto va = (li && li->vAlign != VAnchor::None) ? li->vAlign : impl_->childVAlignment_;
            if (va != VAnchor::None)
            {
                float childCross = info[i].cross + info[i].marginCross;
                float available = maxCross - childCross;
                if (available > 0.f)
                {
                    switch (va)
                    {
                    case VAnchor::Bottom:
                        crossPos = available;
                        break;
                    case VAnchor::VCenter:
                        crossPos = available / 2.f;
                        break;
                    default:
                        break;
                    }
                }
            }
        }
        else
        {
            // VBox cross-axis = horizontal (per-child HAnchor, fallback to global)
            auto* li = dynamic_cast<const UIBoxLayoutInfo*>(this->layoutInfo(child));
            auto ha = (li && li->hAlign != HAnchor::None) ? li->hAlign : impl_->childAlignment_;
            if (ha != HAnchor::None)
            {
                float childCross = info[i].cross + info[i].marginCross;
                float available = maxCross - childCross;
                if (available > 0.f)
                {
                    switch (ha)
                    {
                    case HAnchor::Right:
                        crossPos = available;
                        break;
                    case HAnchor::HCenter:
                        crossPos = available / 2.f;
                        break;
                    default:
                        break;
                    }
                }
            }
        }

        child->setPosition(isH
            ? Vec2{mainPos, crossPos}
            : Vec2{crossPos, mainPos});
    }

    // -- Auto-size own extent (RP-16, shared tail on UILayout) ---------
    // Px units / the fixed flag keep their current value; other axes
    // adopt the computed content extent.
    {
        float totalMain = pos - gap;
        Vec2 computed = isH
            ? Vec2{totalMain + padding().x * 2.f, maxCross + padding().y * 2.f}
            : Vec2{maxCross + padding().x * 2.f, totalMain + padding().y * 2.f};
        autoSizeSelf(computed,
                     hasFixedSize() || widthUnit().type == UIUnitType::Pixels,
                     hasFixedSize() || heightUnit().type == UIUnitType::Pixels);
    }
}

} // namespace loom::ui
