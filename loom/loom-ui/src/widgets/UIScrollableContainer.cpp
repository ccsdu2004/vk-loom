#include <loom_ext/ui/widgets/UIScrollableContainer.h>

#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/widgets/UIScrollBar.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace loom::ui {

struct UIScrollableContainer::Impl {
    std::shared_ptr<UIWidget> content;
    UIScrollBar* scroll_bar = nullptr;
    float scroll_step = 30.0f;
    float offset = 0.0f;
    float content_height = 0.0f;
    bool in_relayout = false;
};

UIScrollableContainer::UIScrollableContainer()
    : UIScrollableContainer(WidgetType::Box) {}

UIScrollableContainer::UIScrollableContainer(WidgetType type)
    : UILayout(type, 0.0f), impl_(std::make_unique<Impl>()) {
    setSize({240.0f, 200.0f});
    createScrollBar();
}

UIScrollableContainer::~UIScrollableContainer() = default;

void UIScrollableContainer::createScrollBar() {
    auto bar = std::make_shared<UIScrollBar>();
    bar->setSize({sizes::kScrollbarWidth, 160.0f});
    impl_->scroll_bar = bar.get();
    UILayout::addWidget(bar);
    bar->onValueChanged().connect([this](float value) {
        impl_->offset = value;
        if (impl_->content) {
            impl_->content->setPosition({0.0f, -impl_->offset});
        }
    });
}

void UIScrollableContainer::setContent(std::shared_ptr<UIWidget> content) {
    if (impl_->content) {
        removeChild(*impl_->content);
        impl_->content.reset();
    }
    if (!content) {
        return;
    }
    impl_->content = std::move(content);
    UILayout::addWidget(impl_->content);
    impl_->content->setPosition({0.0f, -impl_->offset});
    doRelayout();
}

UIWidget* UIScrollableContainer::content() const noexcept {
    return impl_->content.get();
}

void UIScrollableContainer::setScrollStep(float step) {
    impl_->scroll_step = std::max(1.0f, step);
}

float UIScrollableContainer::scrollStep() const noexcept {
    return impl_->scroll_step;
}

void UIScrollableContainer::setScrollOffset(float offset) {
    const float max_offset =
        std::max(0.0f, impl_->content_height - contentRect().size.y);
    impl_->offset = std::clamp(offset, 0.0f, max_offset);
    if (impl_->content) {
        impl_->content->setPosition({0.0f, -impl_->offset});
    }
    if (impl_->scroll_bar) {
        impl_->scroll_bar->setValue(impl_->offset);
    }
    impl_->in_relayout = false;
}

float UIScrollableContainer::scrollOffset() const noexcept {
    return impl_->offset;
}

UIScrollBar* UIScrollableContainer::scrollBar() const noexcept {
    return impl_->scroll_bar;
}

void UIScrollableContainer::doRelayout() {
    if (impl_->in_relayout) {
        return;
    }
    impl_->in_relayout = true;
    const Rect bounds = contentRect();
    const float bar_width = sizes::kScrollbarWidth;
    if (impl_->content) {
        impl_->content_height = impl_->content->naturalSize().y;
        impl_->content->setPosition({0.0f, -impl_->offset});
        impl_->content->setSize(
            {std::max(0.0f, bounds.size.x - bar_width),
             std::max(impl_->content_height, bounds.size.y)});
        if (auto* layout = dynamic_cast<UILayout*>(impl_->content.get())) {
            layout->relayout();
            impl_->content_height =
                std::max(impl_->content_height, impl_->content->size().y);
        }
    }
    if (impl_->scroll_bar) {
        impl_->scroll_bar->setPosition(
            {bounds.size.x - bar_width, 0.0f});
        impl_->scroll_bar->setSize({bar_width, bounds.size.y});
        impl_->scroll_bar->setScrollArea(impl_->content_height,
                                         bounds.size.y);
        impl_->scroll_bar->setValue(impl_->offset);
    }
    impl_->in_relayout = false;
}

void UIScrollableContainer::onChildResized() { doRelayout(); }

bool UIScrollableContainer::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    if (const auto* wheel = event.getIf<Event::MouseWheelScrolled>()) {
        const Vec2 point{static_cast<float>(wheel->position.x),
                         static_cast<float>(wheel->position.y)};
        if (contains(point)) {
            setScrollOffset(impl_->offset - wheel->delta * impl_->scroll_step);
            return true;
        }
    }
    return UILayout::processEvent(event);
}

void UIScrollableContainer::update(float dt) {
    UILayout::update(dt);
    doRelayout();
}

void UIScrollableContainer::draw(RenderTarget& target,
                                 RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const Rect bounds{position(), size()};
    target.pushClip(bounds);
    if (impl_->content && impl_->content->isVisible()) {
        impl_->content->draw(target, states);
    }
    target.popClip();
    if (impl_->scroll_bar && impl_->scroll_bar->isVisible()) {
        impl_->scroll_bar->draw(target, states);
    }
}

}  // namespace loom::ui
