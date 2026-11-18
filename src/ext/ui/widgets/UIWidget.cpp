#include <loom_ext/ui/widgets/UIWidget.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/SizePolicy.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/layout/UILayout.h>
#include <loom_ext/ui/UiFontKeys.h>

#include "../Anim.h"
#include "../ColorUtil.h"

#include <algorithm>
#include <cmath>

// setFixedSize() is a deprecated adapter calling setSize() internally.
#if defined(_MSC_VER)
#pragma warning(disable : 4996)
#endif

namespace loom::ui
{

struct UIWidget::Impl
{
    mutable RoundedRectShape background_;
    WidgetType widgetType_ = WidgetType::Label;
    bool visible_ = true;
    bool enabled_ = true;
    int zOrder_ = 0;
    UIDock dock_;
    State state_ = State::Normal;
    const UIWidgetStyle* style_ = nullptr;
    const UIWidgetStyle* defaultStyle_ = nullptr;
    std::unique_ptr<UIWidgetStyle> ownedDefault_;
    Vec2 padding_{0, 0};
    Vec2 relativeOffset_{0, 0};
    bool hasRelativePos_ = false;

    // -- Hover animation ----------------------------------------
    NumberTween<float> hoverTween_{1.f, sizes::kHoverTweenDuration};  // scale 1.0, ease-out

    // -- State color animation ----------------------------------
    // Blends the current state's pure fill color toward the target state on
    // setState() (normal <-> hover at 250ms ease-out). Textured / nine-patch
    // backgrounds skip color interpolation (currentFillColor() returns the
    // raw state color for those).
    NumberTween<float> colorTween_{1.f, sizes::kColorTweenDuration};
    Color colorFrom_{Color::White};
    Color colorTo_{Color::White};   // cached blended hover color
    Background colorBg_;                    // hover Background wrapper w/ colorTo_
    bool colorAnimEnabled_{true};   // setColorTransition(false) to disable

    // Tree hierarchy
    UIWidget* parent_ = nullptr;
    UIManager* manager_ = nullptr;

    // Layout invalidation
    bool layoutDirty_ = false;

    // Fixed size -- layout containers will not override
    bool fixedSize_ = false;

    // Background fill
    bool drawBackground_ = true;
};

UIWidget::UIWidget()
    : UIWidget(WidgetType::Label)
{
}

UIWidget::UIWidget(WidgetType type)
    : impl_(std::make_unique<Impl>())
{
    impl_->widgetType_ = type;
}

UIWidget::~UIWidget() = default;

// The interactive set is a fixed property of the widget types, not theme
// data: these are the types whose pointer feedback (hover tint/scale) is
// wired into the widgets themselves, so the switch is the single list
// (HC-29 -- an XML flag would only ever mirror this same table).
bool UIWidget::isInteractiveType(WidgetType type)
{
    switch (type)
    {
    case WidgetType::Button:
    case WidgetType::ImageButton:
    case WidgetType::SegmentedControl:
    case WidgetType::TabWidget:
    case WidgetType::CheckBox:
    case WidgetType::RadioButton:
    case WidgetType::ComboBox:
    case WidgetType::Picture:
    case WidgetType::CardItem:
        return true;
    default:
        return false;
    }
}

WidgetType UIWidget::widgetType() const noexcept { return impl_->widgetType_; }

// -- Tree hierarchy -----------------------------------------

UIWidget* UIWidget::parent() const noexcept
{
    return impl_->parent_;
}

void UIWidget::setParent(UIWidget* p)
{
    if (p && !impl_->hasRelativePos_)
    {
        // First time gaining a parent: convert the current (absolute) position
        // into a relative offset from the parent's content area so that the
        // child follows the parent automatically via syncFromParent().
        auto cr = p->contentRect();
        auto pos = impl_->background_.getPosition();
        impl_->relativeOffset_ = {
            pos.x - cr.position.x,
            pos.y - cr.position.y
        };
        impl_->hasRelativePos_ = true;

        // Recompute absolute position from the new offset.  This is a no-op
        // when the parent's content origin is (0,0) -- the common case at
        // construction time -- and becomes meaningful once the parent is
        // positioned, at which point syncFromParent() keeps it in sync.
        impl_->background_.setPosition({
            cr.position.x + impl_->relativeOffset_.x,
            cr.position.y + impl_->relativeOffset_.y
        });
    }
    impl_->parent_ = p;

    // Manager back-pointer follows the parent tree: only root widgets are
    // set by UIManager::addWidget, but non-root widgets (e.g. a panel
    // inside a column) need it too -- UIPanel::setContent and
    // UnitOrderWidget::rebuild inject styles via manager()->applyWidgetStyle.
    if (p && p->impl_->manager_)
        impl_->manager_ = p->impl_->manager_;
}

// -- Geometry ----------------------------------------------

void UIWidget::setPosition(Vec2 pos)
{
    Vec2 oldPos = impl_->background_.getPosition();

    if (impl_->parent_)
    {
        // Has parent -- store as relative offset from parent's content area
        impl_->relativeOffset_ = Vec2(pos.x, pos.y);
        impl_->hasRelativePos_ = true;
        auto cr = impl_->parent_->contentRect();
        impl_->background_.setPosition({cr.position.x + pos.x, cr.position.y + pos.y});
    }
    else
    {
        impl_->background_.setPosition(pos);
    }

    // Position changed -> propagate to children so their absolute
    // coordinates stay in sync with this widget's contentRect.
    if (impl_->background_.getPosition() != oldPos)
    {
        if (auto* container = dynamic_cast<UILayout*>(this))
            for (auto* child : container->children())
                child->syncFromParent();
    }
}

Vec2 UIWidget::position() const noexcept { return impl_->background_.getPosition(); }

namespace
{

/// Epsilon compare for the size short circuits below (UI-P3-3).
bool sameSize(const Vec2& a, Vec2 b)
{
    return std::abs(a.x - b.x) < sizes::kSizeEpsilon
        && std::abs(a.y - b.y) < sizes::kSizeEpsilon;
}

} // namespace

void UIWidget::setSize(Vec2 size)
{
    if (sameSize(impl_->background_.getSize(), size)
        && widthUnit_.type == UIUnitType::Pixels
        && heightUnit_.type == UIUnitType::Pixels)
        return;
    // Explicit pixel sizing is an ownership declaration: the widget (not
    // its parent layout) decides this axis. Layout containers read the
    // size instead of assigning it.
    widthUnit_ = UIUnit::px(size.x);
    heightUnit_ = UIUnit::px(size.y);
    impl_->background_.setSize(size);
    if (impl_->parent_)
        impl_->parent_->onChildResized();
}

void UIWidget::setFixedSize(Vec2 size)
{
    if (impl_->fixedSize_ && sameSize(impl_->background_.getSize(), size))
        return;
    setSize(size);
    impl_->fixedSize_ = true;
}

void UIWidget::setSizeForced(Vec2 size)
{
    widthUnit_ = UIUnit::px(size.x);
    heightUnit_ = UIUnit::px(size.y);
    impl_->background_.setSize(size);
    if (impl_->parent_)
        impl_->parent_->onChildResized();
}

void UIWidget::applyAssignedSize(Vec2 size)
{
    if (sameSize(impl_->background_.getSize(), size))
        return;
    impl_->background_.setSize(size);
    if (impl_->parent_)
        impl_->parent_->onChildResized();
}

bool UIWidget::hasFixedSize() const noexcept
{
    return impl_->fixedSize_;
}

void UIWidget::requestLayout()
{
    impl_->layoutDirty_ = true;
}

bool UIWidget::isLayoutDirty() const noexcept
{
    return impl_->layoutDirty_;
}

void UIWidget::clearLayoutDirty() noexcept
{
    impl_->layoutDirty_ = false;
}

Vec2 UIWidget::size() const noexcept  { return impl_->background_.getSize(); }

void UIWidget::setWidth(const UIUnit& unit)
{
    widthUnit_ = unit;
    requestLayout();
}
void UIWidget::setHeight(const UIUnit& unit)
{
    heightUnit_ = unit;
    requestLayout();
}
Vec2 UIWidget::naturalSize() const { return impl_->background_.getSize(); }

Vec2 UIWidget::naturalSizeForWidth(float /*crossSize*/) const
{
    return naturalSize();
}

void UIWidget::setSizePolicy(const SizePolicy& policy)
{
    widthUnit_  = SizePolicy::toUnit(policy.widthMode,  policy.widthValue,
                                     policy.widthValue);
    heightUnit_ = SizePolicy::toUnit(policy.heightMode, policy.heightValue,
                                     policy.heightValue);
    impl_->fixedSize_ = (policy.widthMode == SizeMode::Fixed)
                      || (policy.heightMode == SizeMode::Fixed);
    requestLayout();
}

SizePolicy UIWidget::sizePolicy() const noexcept
{
    SizePolicy sp;
    sp.widthMode  = SizePolicy::modeFromUnit(widthUnit_);
    sp.heightMode = SizePolicy::modeFromUnit(heightUnit_);
    if (sp.widthMode == SizeMode::Fixed)
        sp.widthValue = widthUnit_.value;
    if (sp.heightMode == SizeMode::Fixed)
        sp.heightValue = heightUnit_.value;
    if (sp.widthMode == SizeMode::Percent)
        sp.widthValue = widthUnit_.value;
    if (sp.heightMode == SizeMode::Percent)
        sp.heightValue = heightUnit_.value;
    if (sp.widthMode == SizeMode::Flex)
        sp.widthValue = widthUnit_.value;
    if (sp.heightMode == SizeMode::Flex)
        sp.heightValue = heightUnit_.value;
    return sp;
}

UIUnit UIWidget::widthUnit() const noexcept  { return widthUnit_; }
UIUnit UIWidget::heightUnit() const noexcept { return heightUnit_; }

void UIWidget::setVisible(bool v)
{
    if (impl_->visible_ == v)
        return;
    impl_->visible_ = v;
    // Visibility changes alter layout (a box skips hidden children):
    // notify the parent directly -- a layoutDirty mark would be consumed
    // by the widget's own UILayout::update (clearLayoutDirty) before the
    // parent's update loop sees it. Without this a child hidden before
    // its first layout (e.g. the unit list behind the briefing) stays at
    // construction-default geometry and covers its siblings when shown.
    if (impl_->parent_)
        impl_->parent_->onChildResized();
}
bool UIWidget::isVisible() const noexcept { return impl_->visible_; }

void UIWidget::setEnabled(bool e)
{
    impl_->enabled_ = e;
    // A disabled widget cannot hold keyboard focus: release it so the
    // manager stops routing keys and hotkey capture is lifted.
    if (!e)
    {
        if (auto* m = manager())
        {
            if (m->focusedWidget() == this)
                m->setFocus(nullptr);
        }
    }
    // Sync state_ so currentFillColor() returns the correct colour.
    // Disabled -> Normal on re-enable; MouseMoved will correct to
    // Hover if the pointer is currently over the widget.
    if (!e)
        setState(State::Disabled);
    else if (impl_->state_ == State::Disabled)
        setState(State::Normal);
}
bool UIWidget::isEnabled() const noexcept { return impl_->enabled_; }

UIWidget* UIWidget::hitTest(Vec2 point) const
{
    return (isVisible() && contains(point)) ? const_cast<UIWidget*>(this) : nullptr;
}

void UIWidget::setZOrder(int z)       { impl_->zOrder_ = z; }
int UIWidget::zOrder() const noexcept { return impl_->zOrder_; }

void UIWidget::setDrawBackground(bool draw) { impl_->drawBackground_ = draw; }
bool UIWidget::drawBackground() const noexcept { return impl_->drawBackground_; }

void UIWidget::setCornerRadius(float radius) { impl_->background_.setCornersRadius(radius); }
float UIWidget::cornerRadius() const noexcept { return impl_->background_.getCornersRadius(); }

void UIWidget::setDock(UIDock dock)   { impl_->dock_ = dock; }
const UIDock& UIWidget::dockLayout() const noexcept { return impl_->dock_; }

void UIWidget::setStyle(const UIWidgetStyle* s) { impl_->style_ = s; }
const UIWidgetStyle* UIWidget::style() const noexcept { return impl_->style_; }
const UIWidgetStyle* UIWidget::effectiveStyle() const noexcept
{
    return impl_->style_ ? impl_->style_ : impl_->defaultStyle_;
}

const std::string& UIWidget::fontKey() const noexcept
{
    if (auto* s = effectiveStyle(); s && !s->fontKey.empty())
        return s->fontKey;
    // font::kUI is a const char* -- a by-reference return needs a stable
    // std::string, so the built-in key is held in this constant.
    static const std::string kDefault{font::kUI};
    return kDefault;
}

// -- Relative positioning ------------------------------

void UIWidget::syncFromParent()
{
    if (!impl_->hasRelativePos_ || !impl_->parent_)
        return;
    auto cr = impl_->parent_->contentRect();
    impl_->background_.setPosition({
        cr.position.x + impl_->relativeOffset_.x,
        cr.position.y + impl_->relativeOffset_.y
    });

    // Recursively sync children so the entire subtree follows
    if (auto* container = dynamic_cast<UILayout*>(this))
        for (auto* child : container->children())
            child->syncFromParent();
}

// -- Box model -----------------------------------------

void UIWidget::setPadding(Vec2 hv) { impl_->padding_ = hv; }
Vec2 UIWidget::padding() const noexcept { return impl_->padding_; }

Rect UIWidget::contentRect() const noexcept
{
    auto& p = impl_->padding_;
    auto pos = impl_->background_.getPosition();
    auto sz = impl_->background_.getSize();
    return {
        {pos.x + p.x, pos.y + p.y},
        {std::max(0.f, sz.x - p.x * 2.f), std::max(0.f, sz.y - p.y * 2.f)}
    };
}

float UIWidget::currentHoverScale() const noexcept
{
    return impl_->hoverTween_.current();
}

void UIWidget::setColorTransition(bool enabled)
{
    impl_->colorAnimEnabled_ = enabled;
    if (!enabled)
        impl_->colorTween_.setImmediate(1.f);
}

bool UIWidget::colorTransitionEnabled() const noexcept
{
    return impl_->colorAnimEnabled_;
}

void UIWidget::setColorTransitionDuration(float seconds)
{
    impl_->colorTween_.setDuration(seconds);
}

void UIWidget::setBaseColor(Color color)
{
    impl_->colorFrom_ = color;
}

Color UIWidget::baseColor() const noexcept
{
    return impl_->colorFrom_;
}

Transform2D UIWidget::getHoverTransform() const
{
    float s = impl_->hoverTween_.current();
    if (s == 1.f)
        return Transform2D::Identity;

    auto pos = impl_->background_.getPosition();
    auto sz = impl_->background_.getSize();
    Vec2 c = {pos.x + sz.x * 0.5f,
                      pos.y + sz.y * 0.5f};

    Transform2D t;
    t.translate({c.x, c.y});
    t.scale({s, s});
    t.translate({-c.x, -c.y});
    return t;
}

void UIWidget::update(float dt)
{
    impl_->hoverTween_.update(dt);
    impl_->colorTween_.update(dt);
}

UIWidget::State UIWidget::currentState() const noexcept
{
    return impl_->state_;
}

bool UIWidget::contains(Vec2 point) const
{
    if (!impl_->visible_) return false;
    auto pos = impl_->background_.getPosition();
    auto sz = impl_->background_.getSize();
    return point.x >= pos.x && point.x <= pos.x + sz.x
        && point.y >= pos.y && point.y <= pos.y + sz.y;
}

bool UIWidget::processEvent(const Event& event)
{
    if (!impl_->visible_ || !impl_->enabled_)
        return false;

// (UILayout handles delegation to children)

    // MouseMoved is NOT consumed -- siblings need it too for correct
    // hover tracking.  Only return false (don't block).
    if (const auto* evMouseMoved = event.getIf<Event::MouseMoved>(); evMouseMoved)
    {
        Vec2 pt(static_cast<float>(evMouseMoved->position.x),
                static_cast<float>(evMouseMoved->position.y));
        bool inside = contains(pt);

        if (impl_->state_ == State::Normal && inside)
            setState(State::Hover);
        else if (impl_->state_ == State::Hover && !inside)
            setState(State::Normal);
        // Don't transition Pressed -> Normal while mouse is held (drag-cancel
        // feedback): the release handler does that.  This branch mirrors the
        // release handler's outside-inside check but without flipping state
        // early, so the pressed visual stays until the button is released.
        else if (impl_->state_ == State::Pressed && !inside)
            setState(State::Normal);
        return false;  // do NOT consume, let siblings process
    }
    else if (const auto* evMouseButtonPressed = event.getIf<Event::MouseButtonPressed>();
             evMouseButtonPressed && evMouseButtonPressed->button == Mouse::Button::Left)
    {
        Vec2 pt(static_cast<float>(evMouseButtonPressed->position.x),
                static_cast<float>(evMouseButtonPressed->position.y));
        if (contains(pt) && impl_->state_ != State::Disabled)
        {
            // A focusable widget requests keyboard focus when clicked.
            if (acceptsFocus())
            {
                if (auto* m = manager())
                    m->setFocus(this);
            }
            setState(State::Pressed);
            return true;
        }
    }
    else if (const auto* evMouseButtonReleased = event.getIf<Event::MouseButtonReleased>();
             evMouseButtonReleased && evMouseButtonReleased->button == Mouse::Button::Left)
    {
        if (impl_->state_ == State::Pressed)
        {
            Vec2 pt(static_cast<float>(evMouseButtonReleased->position.x),
                    static_cast<float>(evMouseButtonReleased->position.y));
            if (contains(pt))
                setState(State::Hover);
            else
                setState(State::Normal);
            return true;
        }
    }
    return false;
}

bool UIWidget::releasedInside(const Event& event) const
{
    const auto* ev = event.getIf<Event::MouseButtonReleased>();
    return ev && ev->button == Mouse::Button::Left
        && currentState() == State::Hover;
}

void UIWidget::draw(RenderTarget& target, RenderStates states) const
{
    // Default implementation: fill the widget area with the current
    // state's Background (solid colour or texture; nine-slice when the
    // background carries a middle region -- the widget's own cornerRadius
    // is ignored in that case, the skin provides the rounded corners).
    // Subclasses override this for richer rendering (text, icon, ...);
    // call UIWidget::draw() inside the override to get the base fill.
    if (!impl_->visible_ || !impl_->drawBackground_)
        return;

    if (auto* bg = currentBackground())
    {
        const auto pos = impl_->background_.getPosition();
        const auto sz = impl_->background_.getSize();
        bg->draw(target, {{pos.x, pos.y}, {sz.x, sz.y}}, states);
    }
}

void UIWidget::onStateChanged(State /*from*/, State /*to*/)
{
    // Default no-op; subclasses may override
}

Color UIWidget::currentFillColor() const noexcept
{
    // Returns the colour of the current state's background.
    // When the background uses a texture, this still returns the
    // color_ field (the texure key is independent) for callers
    // that only need a colour hint.
    const Background* background = currentBackground();
    return background ? background->color() : Color::White;
}

const Background* UIWidget::currentBackground() const noexcept
{
    auto* s = effectiveStyle();
    if (!s)
        return nullptr;

    // Defensive: if enabled_ was set to false without the state machine
    // being updated (e.g. a subclass bypasses setEnabled), still render
    // as disabled.
    State effectiveState = (!impl_->enabled_ && impl_->state_ != State::Disabled)
        ? State::Disabled
        : impl_->state_;

    switch (effectiveState)
    {
    case State::Hover:
    {
        // Animate the solid fill from baseColor() to the hover colour via
        // colorTween_ (eased, driven in update()). Texture / nine-patch
        // backgrounds skip interpolation -- the texture is the look, and
        // blending its tint would wash it out. Because the blended colour
        // is a temporary, currentBackground() cannot return it: we persist
        // it in colorBg_ (a copy of the hover Background carrying the blended
        // colour) and hand out that stable address instead. Callers that
        // want the pure state colour use currentFillColor().
        const auto& hoverBg = s->hover;
        if (colorTransitionEnabled() && !hoverBg.isTexture() && !hoverBg.isNinePatch())
        {
            impl_->colorTo_ = detail::colorLerp(
                impl_->colorFrom_, hoverBg.color(),
                impl_->colorTween_.current());
            impl_->colorBg_ = hoverBg;
            impl_->colorBg_.color() = impl_->colorTo_;
            return &impl_->colorBg_;
        }
        return &s->hover;
    }
    case State::Pressed:  return &s->pressed;
    case State::Disabled: return &s->disabled;
    case State::Normal:
    default:              return &s->normal;
    }
}

void UIWidget::setWidgetType(WidgetType type)
{
    impl_->widgetType_ = type;
}

void UIWidget::setState(State state)
{
    if (impl_->state_ == state)
        return;

    State old = impl_->state_;
    impl_->state_ = state;

    // Start hover scale animation when entering hover, reset when leaving.
    // Only interactive widgets animate; non-interactive widgets stay
    // visually inert under the pointer. The scale is style-driven (XML
    // <State name="hover"><hoverScale>...), falling back to the built-in.
    float scale = sizes::kHoverScale;
    if (state == State::Hover && isInteractiveType(widgetType()))
    {
        if (auto* s = effectiveStyle(); s && s->hoverScale)
            scale = *s->hoverScale;
    }
    else
    {
        scale = 1.f;
    }
    impl_->hoverTween_.setTarget(scale);

    onStateChanged(old, state);
}

void UIWidget::setOwnedDefaultStyle(std::unique_ptr<UIWidgetStyle> style)
{
    impl_->ownedDefault_ = std::move(style);
    impl_->defaultStyle_ = impl_->ownedDefault_.get();
}

void UIWidget::setManager(UIManager* m)
{
    impl_->manager_ = m;
    // Push down to the subtree: UIManager::addWidget only calls setManager
    // on the root, but non-root widgets (a panel inside a column) need the
    // back-pointer too -- UIPanel::setContent / UnitOrderWidget::rebuild
    // inject styles via manager()->applyWidgetStyle().
    if (auto* container = dynamic_cast<UILayout*>(this))
        for (auto* child : container->children())
            child->setManager(m);
}

UIManager* UIWidget::manager() const noexcept
{
    return impl_->manager_;
}

void UIWidget::setManagerDefaultStyle(const UIWidgetStyle* style)
{
    impl_->defaultStyle_ = style;
}

void UIWidget::onChildResized() {}

bool UIWidget::acceptsFocus() const { return false; }

void UIWidget::handleFocusGained() {}

void UIWidget::handleFocusLost() {}

void UIWidget::handleManagerDestroyed() {}

} // namespace loom::ui
