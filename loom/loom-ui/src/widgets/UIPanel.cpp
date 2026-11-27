#include <loom_ext/ui/widgets/UIPanel.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIPanelStyle.h>
#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace loom::ui {

struct UIPanel::Impl {
    String title;
    std::shared_ptr<UIWidget> content;
    UIPanelStyle panel_style;
    bool auto_fit_content = false;
    bool fitting = false;
    bool draggable = true;
    bool geometry_override = false;
    bool dragging = false;
    Vec2 drag_offset{0.0f, 0.0f};
    std::optional<Rect> drag_clamp_rect;
};

UIPanel::UIPanel()
    : UILayout(WidgetType::Panel, 6.0f), impl_(std::make_unique<Impl>()) {
    impl_->panel_style = *UIPanelStyle::makeDefault();
    setStyle(&impl_->panel_style);
    setSize({300.0f, 200.0f});
    const float inset = impl_->panel_style.contentInset;
    setPadding({inset, impl_->panel_style.titleBarHeight + inset});
}

UIPanel::~UIPanel() = default;

void UIPanel::setTitle(const String& title) { impl_->title = title; }

const String& UIPanel::title() const noexcept { return impl_->title; }

void UIPanel::setContent(std::shared_ptr<UIWidget> content) {
    if (impl_->content) {
        removeChild(*impl_->content);
        impl_->content.reset();
    }
    if (!content) {
        return;
    }
    impl_->content = std::move(content);
    UILayout::addWidget(impl_->content);
    if (auto* ui_manager = manager()) {
        ui_manager->applyWidgetStyle(*impl_->content);
    }
    if (impl_->auto_fit_content) {
        fitToContent();
    } else {
        relayoutContent();
    }
}

UIWidget* UIPanel::content() const noexcept { return impl_->content.get(); }

void UIPanel::setAutoFitContent(bool fit) {
    impl_->auto_fit_content = fit;
    if (fit && impl_->content) {
        fitToContent();
    }
}

bool UIPanel::autoFitContent() const noexcept {
    return impl_->auto_fit_content;
}

void UIPanel::fitToContent() {
    if (!impl_->content || impl_->fitting) {
        return;
    }
    impl_->fitting = true;
    const Vec2 natural = impl_->content->naturalSize();
    const float inset = impl_->panel_style.contentInset;
    const float width = std::max(64.0f, natural.x + inset * 2.0f);
    const float height = std::max(
        40.0f, natural.y + impl_->panel_style.titleBarHeight + inset * 2.0f);
    setSize({width, height});
    relayoutContent();
    impl_->fitting = false;
}

void UIPanel::relayoutContent() {
    if (!impl_->content) {
        return;
    }
    impl_->content->setPosition({0.0f, 0.0f});
    const Rect content = contentRect();
    impl_->content->setSize(content.size);
    if (auto* layout = dynamic_cast<UILayout*>(impl_->content.get())) {
        layout->relayout();
    }
}

void UIPanel::applyThemeStyle() {
    if (auto* ui_manager = manager()) {
        if (const UIWidgetStyle* base = ui_manager->widgetStyle(WidgetType::Panel)) {
            if (const auto* style = dynamic_cast<const UIPanelStyle*>(base)) {
                impl_->panel_style.bodyColor =
                    style->normal.color() != colors::kWidgetNormal
                        ? style->normal
                        : style->bodyColor;
                impl_->panel_style.titleBarColor = style->titleBarColor;
                impl_->panel_style.borderColor = style->borderColor;
                impl_->panel_style.titleTextColor = style->titleTextColor;
                if (!impl_->geometry_override) {
                    impl_->panel_style.titleBarHeight = style->titleBarHeight;
                    impl_->panel_style.titleFontSize = style->titleFontSize;
                    impl_->panel_style.titleAlignment = style->titleAlignment;
                    impl_->panel_style.contentInset = style->contentInset;
                    const float inset = impl_->panel_style.contentInset;
                    const Vec2 target{inset,
                                      impl_->panel_style.titleBarHeight + inset};
                    if (padding() != target) {
                        setPadding(target);
                    }
                }
            }
        }
    }
}

void UIPanel::onThemeUpdated() { applyThemeStyle(); }
void UIPanel::onChildResized() {
    if (impl_->auto_fit_content && impl_->content) {
        fitToContent();
    }
}

void UIPanel::doRelayout() { relayoutContent(); }

void UIPanel::setDraggable(bool draggable) { impl_->draggable = draggable; }

bool UIPanel::isDraggable() const noexcept { return impl_->draggable; }

void UIPanel::setDragClampRect(Rect rect) { impl_->drag_clamp_rect = rect; }

void UIPanel::clearDragClampRect() { impl_->drag_clamp_rect.reset(); }

void UIPanel::setTitleBarHeight(float height) {
    impl_->geometry_override = true;
    impl_->panel_style.titleBarHeight = std::max(0.0f, height);
    const float inset = impl_->panel_style.contentInset;
    setPadding({inset, impl_->panel_style.titleBarHeight + inset});
    relayoutContent();
}

float UIPanel::titleBarHeight() const noexcept {
    return impl_->panel_style.titleBarHeight;
}

void UIPanel::setTitleFontSize(unsigned size) {
    impl_->geometry_override = true;
    impl_->panel_style.titleFontSize = size;
}

unsigned UIPanel::titleFontSize() const noexcept {
    return impl_->panel_style.titleFontSize;
}

void UIPanel::setContentInset(float inset) {
    impl_->geometry_override = true;
    impl_->panel_style.contentInset = std::max(0.0f, inset);
    const float ci = impl_->panel_style.contentInset;
    setPadding({ci, impl_->panel_style.titleBarHeight + ci});
    relayoutContent();
}

float UIPanel::contentInset() const noexcept {
    return impl_->panel_style.contentInset;
}

void UIPanel::setTitleAlignment(HAnchor align) {
    impl_->geometry_override = true;
    impl_->panel_style.titleAlignment = align;
}

HAnchor UIPanel::titleAlignment() const noexcept {
    return impl_->panel_style.titleAlignment;
}

void UIPanel::setVisible(bool visible) {
    UIWidget::setVisible(visible);
    if (visible) {
        relayoutContent();
    }
}

void UIPanel::toggle() { setVisible(!isVisible()); }

void UIPanel::update(float dt) {
    applyThemeStyle();
    UILayout::update(dt);
    if (impl_->auto_fit_content) {
        fitToContent();
    } else if (impl_->content) {
        const Rect content = contentRect();
        if (std::abs(impl_->content->size().x - content.size.x) > 1.0f ||
            std::abs(impl_->content->size().y - content.size.y) > 1.0f) {
            relayoutContent();
        }
    }
}

bool UIPanel::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }

    Vec2i mouse{0, 0};
    if (const auto* moved = event.getIf<Event::MouseMoved>()) {
        mouse = moved->position;
    } else if (const auto* pressed =
                   event.getIf<Event::MouseButtonPressed>()) {
        mouse = pressed->position;
    } else if (const auto* released =
                   event.getIf<Event::MouseButtonReleased>()) {
        mouse = released->position;
    }
    const Vec2 point{static_cast<float>(mouse.x),
                     static_cast<float>(mouse.y)};
    const Rect title_rect{
        position(),
        {size().x, impl_->panel_style.titleBarHeight}};

    if (const auto* pressed = event.getIf<Event::MouseButtonPressed>();
        pressed && pressed->button == Mouse::Button::Left &&
        impl_->draggable && title_rect.contains(point)) {
        impl_->dragging = true;
        if (dockLayout().isDocked()) {
            setDock(UIDock{});
        }
        impl_->drag_offset = point - position();
        return true;
    }

    if (const auto* moved = event.getIf<Event::MouseMoved>();
        moved && impl_->dragging) {
        Vec2 new_position = point - impl_->drag_offset;
        Rect clamp;
        bool has_clamp = false;
        if (impl_->drag_clamp_rect) {
            clamp = *impl_->drag_clamp_rect;
            has_clamp = true;
        } else if (const UIManager* ui_manager = manager();
                   ui_manager != nullptr && ui_manager->uiSize().x > 0.0f) {
            clamp = {{0.0f, 0.0f}, ui_manager->uiSize()};
            has_clamp = true;
        }
        if (has_clamp) {
            const float max_x =
                std::max(clamp.position.x,
                         clamp.position.x + clamp.size.x - size().x);
            const float max_y =
                std::max(clamp.position.y,
                         clamp.position.y + clamp.size.y - size().y);
            new_position.x = std::clamp(new_position.x, clamp.position.x,
                                        max_x);
            new_position.y = std::clamp(new_position.y, clamp.position.y,
                                        max_y);
        }
        setPosition(new_position);
        return true;
    }

    if (const auto* released = event.getIf<Event::MouseButtonReleased>();
        released && released->button == Mouse::Button::Left &&
        impl_->dragging) {
        impl_->dragging = false;
        return true;
    }

    return UILayout::processEvent(event);
}

void UIPanel::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const Rect bounds{position(), size()};
    const float title_height = impl_->panel_style.titleBarHeight;
    const Rect title_rect{bounds.position, {bounds.size.x, title_height}};
    const Rect body_rect{
        {bounds.position.x, bounds.position.y + title_height},
        {bounds.size.x, std::max(0.0f, bounds.size.y - title_height)}};

    impl_->panel_style.bodyColor.draw(target, bounds, states);
    impl_->panel_style.titleBarColor.draw(target, title_rect, states);

    const float border = impl_->panel_style.borderThickness;
    if (border > 0.0f && !impl_->panel_style.bodyColor.isTexture()) {
        const Color color = impl_->panel_style.borderColor;
        target.fillRect({{bounds.position.x, bounds.position.y},
                         {bounds.size.x, border}},
                        color);
        target.fillRect({{bounds.position.x, bounds.bottom() - border},
                         {bounds.size.x, border}},
                        color);
        target.fillRect({{bounds.position.x, bounds.position.y},
                         {border, bounds.size.y}},
                        color);
        target.fillRect({{bounds.right() - border, bounds.position.y},
                         {border, bounds.size.y}},
                        color);
    }

    if (!impl_->title.empty()) {
        const UIManager* ui_manager = manager();
        UiText* text = ui_manager != nullptr ? ui_manager->textRenderer()
                                             : nullptr;
        if (text != nullptr && text->valid()) {
            TextRunStyle style;
            style.size = static_cast<int>(impl_->panel_style.titleFontSize);
            style.color = impl_->panel_style.titleTextColor;
            const float pad = sizes::kPanelTitlePad;
            TextMetrics metrics = text->measure(impl_->title, style);
            Rect title_text_rect{
                {title_rect.position.x + pad,
                 title_rect.position.y +
                     std::max(0.0f, (title_height - metrics.height) * 0.5f)},
                {std::max(0.0f, title_rect.size.x - pad * 2.0f),
                 metrics.height}};
            TextDrawCommand command;
            command.text = impl_->title;
            command.rect = title_text_rect;
            command.style = style;
            command.align = impl_->panel_style.titleAlignment == HAnchor::HCenter
                                ? TextAlign::Center
                                : (impl_->panel_style.titleAlignment ==
                                           HAnchor::Right
                                       ? TextAlign::Right
                                       : TextAlign::Left);
            text->draw(target, command);
        }
    }

    target.pushClip(body_rect);
    for (UIWidget* child : children()) {
        if (child->isVisible()) {
            child->draw(target, states);
        }
    }
    target.popClip();
}

}  // namespace loom::ui
