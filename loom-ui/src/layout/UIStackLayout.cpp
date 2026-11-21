#include <loom_ext/ui/layout/UIStackLayout.h>
#include <loom_ext/ui/layout/UILayout.h>
#include <loom_ext/ui/layout/UIBox.h>
#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <functional>
#include <string>
#include <vector>

namespace loom::ui
{

// Sentinel returned by the page-unit resolvers for Pixels/Natural pages:
// those are content-sized, so the caller keeps the widget's own size
// instead of a unit-derived one. Negative floats can't come out of a
// real unit resolve, so -1 doubles as the "not unit-sized" marker.
constexpr float kContentSized = -1.f;

struct UIStackLayout::Impl
{
    struct Page
    {
        Page(std::string n, UIWidget* w) : name(std::move(n)), widget(w) {}
        std::string name;
        UIWidget* widget;
    };

    std::vector<Page> pages;
    std::size_t current = 0;
    Vec2 baseSize_{0.f, 0.f};

    /// Effective reference size for percent/flex pages. An explicitly set
    /// base size wins; otherwise fall back to the UIManager's uiSize()
    /// (the laid-out window area), then to the parent's content area, so
    /// percent/flex pages resolve against a real reference without a
    /// manual setBaseSize() call.
    Vec2 resolveBaseSize(const UIStackLayout* self) const
    {
        if (baseSize_.x > 0.f && baseSize_.y > 0.f)
            return baseSize_;
        if (auto* m = self->manager())
        {
            Vec2 ui = m->uiSize();
            if (ui.x > 0.f && ui.y > 0.f)
                return ui;
        }
        if (auto* p = self->parent())
        {
            Vec2 ps = p->contentRect().size;
            if (ps.x > 0.f && ps.y > 0.f)
                return ps;
        }
        return baseSize_;   // nothing available -- keep explicit (0,0)
    }

    void layoutCurrentPage(UIStackLayout* self)
    {
        if (current >= pages.size()) 
            return;
        auto* w = pages[current].widget;

        // Pages with unit-based sizes (percent/flex) are sized against the
        // reference base size (usually the window): an auto-sized page
        // keeps a tiny natural extent (its width collapses to the padding),
        // so percent children ?e.g. the comparison columns ?would lay out
        // at near-zero width and overlap. Content-sized pages (fixed or
        // auto-fit panels) keep their own size, and the stack follows the
        // page so it wraps the content instead of filling the window.
        //
        // Flex here means "fill the whole base size" (a stack shows one
        // page at a time, so there are no siblings to split with ?unlike
        // UIBox where Flex is proportional). Pixels/Natural signal a
        // content-sized page via the -1 sentinel.
        auto resolvePageUnit = [](const UIUnit& u, float avail) -> float
        {
            if (u.type == UIUnitType::Flex)
                return avail;
            if (u.type == UIUnitType::Percent)
                return u.resolve(avail);
            return kContentSized; // Pixels / Natural: content-sized
        };

        auto wu = w->widthUnit();
        auto hu = w->heightUnit();
        auto ref = resolveBaseSize(self);
        float wpx = resolvePageUnit(wu, ref.x);
        float hpx = resolvePageUnit(hu, ref.y);
        bool unitSized = wpx >= 0.f || hpx >= 0.f;

        // Idempotent: only apply (and re-sync) when the geometry actually
        // changed, so the per-frame update() call goes quiet once the
        // layout has converged.
        bool changed = false;
        if (unitSized)
        {
            Vec2 target{wpx >= 0.f ? wpx : w->size().x,
                                hpx >= 0.f ? hpx : w->size().y};
            if (w->size() != target)
            {
                assignPixels(*w, target);
                changed = true;
            }
        }
        else if (self->size() != w->size())
        {
            assignPixels(*self, w->size());
            changed = true;
        }

        const auto& dock = w->dockLayout();
        if (dock.isDocked())
        {
            Vec2 targetPos = dock.resolve(w->size(), self->size());
            if (w->position() != targetPos)
            {
                w->setPosition(targetPos);
                changed = true;
            }
        }

        if (changed)
            syncChildren(w);
    }

    static void syncChildren(UIWidget* parent)
    {
        if (!parent)
            return;
        auto* container = dynamic_cast<UILayout*>(parent);
        if (!container)
            return;
        for (auto* child : container->children())
        {
            child->syncFromParent();
            syncChildren(child);
        }
    }
};

UIStackLayout::UIStackLayout()
    : UILayout(WidgetType::Box, sizes::kLayoutSpacing)
    , impl_(std::make_unique<Impl>())
{
}

UIStackLayout::~UIStackLayout() = default;

void UIStackLayout::setBaseSize(Vec2 size)
{
    impl_->baseSize_ = size;
}

Vec2 UIStackLayout::baseSize() const noexcept
{
    return impl_->baseSize_;
}

void UIStackLayout::addPage(const std::string& name, std::shared_ptr<UIWidget> widget)
{
    if (!widget) return;

    if (!impl_->pages.empty())
        widget->setVisible(false);

    // Re-trigger layout so auto-sizing uses correct natural sizes
    if (auto* box = dynamic_cast<UIBox*>(widget.get()))
        box->relayout();

    auto& ref = addWidget(std::move(widget));
    // addWidget converts the current absolute position into a relative
    // offset from the parent's content area. A page always sits at the
    // content origin reset the offset, otherwise a stack that was
    // already positioned (e.g. by a parent's setPosition propagation)
    // would pin the page to a negative offset (top-left corner).
    ref.setPosition({0, 0});
    impl_->pages.emplace_back(Impl::Page{name, &ref});
}

void UIStackLayout::showPage(const std::string& name)
{
    for (std::size_t i = 0; i < impl_->pages.size(); ++i)
    {
        if (impl_->pages[i].name == name)
        {
            if (i == impl_->current) return;
            if (impl_->current < impl_->pages.size())
                impl_->pages[impl_->current].widget->setVisible(false);
            impl_->pages[i].widget->setVisible(true);
            impl_->current = i;
            impl_->layoutCurrentPage(this);
            return;
        }
    }
}

void UIStackLayout::nextPage()
{
    if (impl_->pages.empty()) 
        return;
    if (impl_->current < impl_->pages.size())
        impl_->pages[impl_->current].widget->setVisible(false);
    impl_->current = (impl_->current + 1) % impl_->pages.size();
    impl_->pages[impl_->current].widget->setVisible(true);
    impl_->layoutCurrentPage(this);
}

void UIStackLayout::prevPage()
{
    if (impl_->pages.empty()) 
        return;
    if (impl_->current < impl_->pages.size())
        impl_->pages[impl_->current].widget->setVisible(false);
    impl_->current = (impl_->current == 0) ? impl_->pages.size() - 1 : impl_->current - 1;
    impl_->pages[impl_->current].widget->setVisible(true);
    impl_->layoutCurrentPage(this);
}

std::size_t UIStackLayout::pageCount() const noexcept
{
    return impl_->pages.size();
}

std::size_t UIStackLayout::currentIndex() const noexcept
{
    return impl_->current;
}

const std::string& UIStackLayout::currentName() const
{
    static const std::string kEmpty;
    if (impl_->current < impl_->pages.size())
        return impl_->pages[impl_->current].name;
    return kEmpty;
}

Vec2 UIStackLayout::naturalSize() const
{
    // Content-sized pages (whichever is current) decide the natural
    // extent. Percent/flex pages drive the size from the base reference,
    // resolved like layoutCurrentPage: Flex = full base size, Percent =
    // percentage of it. Nested boxes recurse through their own
    // naturalSize(), which measures children even before their first
    // update (freshly built labels return text bounds from the font).
    auto* w = (impl_->current < impl_->pages.size())
        ? impl_->pages[impl_->current].widget : nullptr;
    if (!w)
        return {0.f, 0.f};
    auto resolvePageUnit = [](const UIUnit& u, float avail) -> float
    {
        if (u.type == UIUnitType::Flex)
            return avail;
        if (u.type == UIUnitType::Percent)
            return u.resolve(avail);
        return kContentSized; // Pixels / Natural: content-sized
    };
    auto ref = impl_->resolveBaseSize(this);
    float wpx = resolvePageUnit(w->widthUnit(), ref.x);
    float hpx = resolvePageUnit(w->heightUnit(), ref.y);
    bool unitSized = wpx >= 0.f || hpx >= 0.f;
    if (unitSized)
    {
        auto axisSize = [](const UIUnit& unit, float resolved, float natural) -> float
        {
            // Flex / Percent resolved to a real pixel extent.
            if (resolved >= 0.f)
                return resolved;
            // Pixels: an explicit fixed size wins over the measured content.
            if (unit.type == UIUnitType::Pixels)
                return unit.value;
            // Natural: the page's own content decides.
            return natural;
        };
        Vec2 ns = w->naturalSize();
        return {axisSize(w->widthUnit(), wpx, ns.x),
                axisSize(w->heightUnit(), hpx, ns.y)};
    }
    return w->naturalSize();
}

void UIStackLayout::update(float dt)
{
    if (impl_->current >= impl_->pages.size()) return;

    impl_->layoutCurrentPage(this);

    std::function<void(UIWidget*)> updateTree = [&](UIWidget* w) {
        w->update(dt);
        if (auto* c = dynamic_cast<UILayout*>(w))
            for (auto* child : c->children())
                updateTree(child);
    };
    updateTree(impl_->pages[impl_->current].widget);
}

bool UIStackLayout::processEvent(const Event& event)
{
    if (impl_->current < impl_->pages.size())
        return impl_->pages[impl_->current].widget->processEvent(event);
    return false;
}

void UIStackLayout::draw(RenderTarget& target, RenderStates states) const
{
    if (impl_->current < impl_->pages.size())
        impl_->pages[impl_->current].widget->draw(target, states);
}

} // namespace loom::ui
