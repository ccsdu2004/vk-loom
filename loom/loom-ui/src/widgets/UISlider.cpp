#include <loom_ext/ui/widgets/UISlider.h>

#include <loom_ext/ui/style/UISliderStyle.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::ui {

struct UISlider::Impl {
    float min_value = 0.0f;
    float max_value = 1.0f;
    float value = 0.0f;
    float step = 0.0f;
    Orientation orientation = Orientation::Horizontal;
    bool dragging = false;
    Signal<float> value_changed;
    UISliderStyle fallback_style;
    std::optional<Color> track_color;
    std::optional<Color> thumb_color;
    std::optional<Color> thumb_hover_color;
    std::optional<Color> thumb_pressed_color;
    std::optional<Vec2> thumb_size;
    std::optional<float> track_thickness;
};

UISlider::UISlider() : UISlider(WidgetType::Slider) {}

UISlider::UISlider(WidgetType type)
    : UIWidget(type), impl_(std::make_unique<Impl>()) {
    setSize({120.0f, 24.0f});
}

UISlider::~UISlider() = default;

void UISlider::setRange(float min, float max) {
    if (max < min) {
        std::swap(min, max);
    }
    impl_->min_value = min;
    impl_->max_value = max;
    setValue(impl_->value);
}

float UISlider::getMinValue() const noexcept { return impl_->min_value; }
float UISlider::getMaxValue() const noexcept { return impl_->max_value; }

void UISlider::setValue(float value) {
    value = std::clamp(value, impl_->min_value, impl_->max_value);
    if (impl_->step > 0.0f) {
        value = impl_->min_value +
                std::round((value - impl_->min_value) / impl_->step) *
                    impl_->step;
        value = std::clamp(value, impl_->min_value, impl_->max_value);
    }
    if (value == impl_->value) {
        return;
    }
    impl_->value = value;
    impl_->value_changed.emit(value);
}

float UISlider::getValue() const noexcept { return impl_->value; }

void UISlider::setStep(float step) {
    impl_->step = std::max(0.0f, step);
    setValue(impl_->value);
}
float UISlider::getStep() const noexcept { return impl_->step; }

void UISlider::setPercent(float percent) {
    percent = std::clamp(percent, 0.0f, 100.0f);
    setValue(impl_->min_value +
             (impl_->max_value - impl_->min_value) * percent / 100.0f);
}

float UISlider::getPercent() const noexcept {
    const float span = impl_->max_value - impl_->min_value;
    if (span <= 0.0f) {
        return 0.0f;
    }
    return (impl_->value - impl_->min_value) / span * 100.0f;
}

void UISlider::setOrientation(Orientation orientation) {
    if (impl_->orientation == orientation) {
        return;
    }
    impl_->orientation = orientation;
    requestLayout();
}

UISlider::Orientation UISlider::getOrientation() const noexcept {
    return impl_->orientation;
}

void UISlider::setTrackColor(Color color) { impl_->track_color = color; }
void UISlider::setThumbColor(Color color) { impl_->thumb_color = color; }
void UISlider::setThumbHoverColor(Color color) {
    impl_->thumb_hover_color = color;
}
void UISlider::setThumbPressedColor(Color color) {
    impl_->thumb_pressed_color = color;
}
void UISlider::setThumbSize(float width, float height) {
    impl_->thumb_size = Vec2{width, height};
}
void UISlider::setCornerRadius(float) {}
void UISlider::setTrackThickness(float thickness) {
    impl_->track_thickness = thickness;
}

Signal<float>& UISlider::onValueChanged() noexcept {
    return impl_->value_changed;
}

void UISlider::setSliderStyle(const UISliderStyle& style) {
    impl_->fallback_style = style;
}

const UISliderStyle& UISlider::sliderStyle() const {
    if (const auto* style = styleAs<UISliderStyle>()) {
        return *style;
    }
    return impl_->fallback_style;
}

float UISlider::thumbLength() const {
    const UISliderStyle& style = sliderStyle();
    return impl_->orientation == Orientation::Horizontal ? style.thumbWidth
                                                         : style.thumbHeight;
}

void UISlider::onTrackClicked(const Vec2& mouse_position, const Rect& content) {
    const float span = impl_->max_value - impl_->min_value;
    if (span <= 0.0f) {
        return;
    }
    float ratio = 0.0f;
    if (impl_->orientation == Orientation::Horizontal) {
        ratio = (mouse_position.x - content.position.x) /
                std::max(1.0f, content.size.x);
    } else {
        ratio = (mouse_position.y - content.position.y) /
                std::max(1.0f, content.size.y);
    }
    setValue(impl_->min_value +
             std::clamp(ratio, 0.0f, 1.0f) * span);
}

bool UISlider::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }

    UIWidget::processEvent(event);

    Vec2 point{0.0f, 0.0f};
    const auto* moved = event.getIf<Event::MouseMoved>();
    const auto* pressed = event.getIf<Event::MouseButtonPressed>();
    const auto* released = event.getIf<Event::MouseButtonReleased>();
    if (moved) {
        point = {static_cast<float>(moved->position.x),
                 static_cast<float>(moved->position.y)};
    } else if (pressed) {
        point = {static_cast<float>(pressed->position.x),
                 static_cast<float>(pressed->position.y)};
    } else if (released) {
        point = {static_cast<float>(released->position.x),
                 static_cast<float>(released->position.y)};
    }

    const Rect content = contentRect();
    if (pressed && pressed->button == Mouse::Button::Left &&
        content.contains(point)) {
        impl_->dragging = true;
        onTrackClicked(point, content);
        return true;
    }
    if (moved && impl_->dragging) {
        onTrackClicked(point, content);
        return true;
    }
    if (released && released->button == Mouse::Button::Left &&
        impl_->dragging) {
        impl_->dragging = false;
        return true;
    }
    return false;
}

void UISlider::update(float dt) { UIWidget::update(dt); }

Vec2 UISlider::naturalSize() const {
    return impl_->orientation == Orientation::Horizontal ? Vec2{120.0f, 24.0f}
                                                         : Vec2{24.0f, 120.0f};
}

void UISlider::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const UISliderStyle& style = sliderStyle();
    const Rect content = contentRect();
    const float thickness =
        impl_->track_thickness.value_or(style.trackThickness);
    const Vec2 thumb_size = impl_->thumb_size.value_or(
        Vec2{style.thumbWidth, style.thumbHeight});
    const float ratio = getPercent() / 100.0f;

    Rect track;
    if (impl_->orientation == Orientation::Horizontal) {
        track = {{content.position.x,
                  content.position.y +
                      (content.size.y - thickness) * 0.5f},
                 {content.size.x, thickness}};
    } else {
        track = {{content.position.x +
                      (content.size.x - thickness) * 0.5f,
                  content.position.y},
                 {thickness, content.size.y}};
    }

    if (impl_->track_color) {
        target.fillRect(track, *impl_->track_color);
    } else {
        style.trackFill.draw(target, track, states);
    }

    const float thumb_len = thumbLength();
    if (thumb_len <= 0.0f) {
        return;
    }
    const float travel =
        impl_->orientation == Orientation::Horizontal
            ? std::max(0.0f, content.size.x - thumb_len)
            : std::max(0.0f, content.size.y - thumb_len);
    const float offset = travel * ratio;

    Rect thumb;
    if (impl_->orientation == Orientation::Horizontal) {
        thumb = {{content.position.x + offset,
                  content.position.y +
                      (content.size.y - thumb_size.y) * 0.5f},
                 {thumb_len, thumb_size.y}};
    } else {
        thumb = {{content.position.x +
                      (content.size.x - thumb_size.x) * 0.5f,
                  content.position.y + offset},
                 {thumb_size.x, thumb_len}};
    }

    const std::optional<Color>* override_color =
        impl_->dragging
            ? &impl_->thumb_pressed_color
            : (currentState() == State::Hover ? &impl_->thumb_hover_color
                                              : &impl_->thumb_color);
    if (*override_color) {
        target.fillRect(thumb, **override_color);
    } else {
        const Background& fill =
            impl_->dragging
                ? style.pressedThumb
                : (currentState() == State::Hover ? style.hoverThumb
                                                  : style.normalThumb);
        fill.draw(target, thumb, states);
    }
}

}  // namespace loom::ui
