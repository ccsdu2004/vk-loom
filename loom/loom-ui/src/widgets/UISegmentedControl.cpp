#include <loom_ext/ui/widgets/UISegmentedControl.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UISegmentedControl::Impl {
    std::vector<String> segments;
    int selected = 0;
    Signal<int> selection_changed;
    UIButtonStyle fallback{WidgetType::SegmentedControl};
};

UISegmentedControl::UISegmentedControl()
    : UIWidget(WidgetType::SegmentedControl),
      impl_(std::make_unique<Impl>()) {
    setSize({280.0f, 30.0f});
}

UISegmentedControl::~UISegmentedControl() = default;

void UISegmentedControl::addSegment(String label) {
    impl_->segments.push_back(std::move(label));
}

void UISegmentedControl::clearSegments() {
    impl_->segments.clear();
    impl_->selected = 0;
}

std::size_t UISegmentedControl::segmentCount() const noexcept {
    return impl_->segments.size();
}

void UISegmentedControl::setSelectedIndex(int index) {
    if (impl_->segments.empty()) {
        impl_->selected = 0;
        return;
    }
    impl_->selected = std::clamp(index, 0,
                                 static_cast<int>(impl_->segments.size()) -
                                     1);
}

int UISegmentedControl::selectedIndex() const noexcept {
    return impl_->selected;
}

Signal<int>& UISegmentedControl::onSelectionChanged() noexcept {
    return impl_->selection_changed;
}

bool UISegmentedControl::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled() || impl_->segments.empty()) {
        return false;
    }
    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        if (!contains(point)) {
            return false;
        }
        const Rect content = contentRect();
        const float segment_width =
            content.size.x / static_cast<float>(impl_->segments.size());
        const int index = std::clamp(
            static_cast<int>((point.x - content.position.x) / segment_width), 0,
            static_cast<int>(impl_->segments.size()) - 1);
        if (index != impl_->selected) {
            impl_->selected = index;
            impl_->selection_changed.emit(index);
        }
        return true;
    }
    return false;
}

void UISegmentedControl::update(float dt) { UIWidget::update(dt); }

Vec2 UISegmentedControl::naturalSize() const {
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || impl_->segments.empty()) {
        return {280.0f, 30.0f};
    }
    TextRunStyle style;
    style.size = 16;
    float width = 32.0f * static_cast<float>(impl_->segments.size());
    for (const String& segment : impl_->segments) {
        width += text->measure(segment, style).width;
    }
    const Vec2 padding_size = padding();
    return {width + padding_size.x * 2.0f, 30.0f};
}

void UISegmentedControl::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible() || impl_->segments.empty()) {
        return;
    }
    const UIButtonStyle* style = styleAs<UIButtonStyle>();
    const UIButtonStyle& s = style != nullptr ? *style : impl_->fallback;
    const Rect content = contentRect();
    const float segment_width =
        content.size.x / static_cast<float>(impl_->segments.size());

    if (s.normal.isTexture()) {
        s.normal.draw(target, content, states);
    } else {
        target.fillRect(content, s.normal.color(), 4.0f);
    }
    if (impl_->selected >= 0 &&
        impl_->selected < static_cast<int>(impl_->segments.size())) {
        const Rect selected{
            {content.position.x +
                 segment_width * static_cast<float>(impl_->selected),
             content.position.y},
            {segment_width, content.size.y}};
        if (s.hover.isTexture()) {
            s.hover.draw(target, selected, states);
        } else {
            target.fillRect(selected, s.hover.color(), 4.0f);
        }
    }

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || !text->valid()) {
        return;
    }
    TextRunStyle run_style;
    run_style.size = 16;
    run_style.color = s.textForState(static_cast<int>(currentState()));
    for (std::size_t i = 0; i < impl_->segments.size(); ++i) {
        const TextMetrics metrics =
            text->measure(impl_->segments[i], run_style);
        const float x = content.position.x +
                        segment_width * static_cast<float>(i) +
                        (segment_width - metrics.width) * 0.5f;
        TextDrawCommand command;
        command.text = impl_->segments[i];
        command.rect = {{std::floor(x),
                         content.position.y +
                             (content.size.y - metrics.height) * 0.5f},
                        {metrics.width, metrics.height}};
        command.style = run_style;
        text->draw(target, command);
    }
}

}  // namespace loom::ui
