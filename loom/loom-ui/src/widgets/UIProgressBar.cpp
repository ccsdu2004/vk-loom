#include <loom_ext/ui/widgets/UIProgressBar.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIProgressBarStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <utility>

namespace loom::ui {

struct UIProgressBar::Impl {
    float min_value = 0.0f;
    float max_value = 1.0f;
    float value = 0.0f;
    float display_value = 0.0f;
    bool indeterminate = false;
    float marquee_phase = 0.0f;
    bool show_text = false;
    String text_format = "{:.0f}%";
    String label_text;
    unsigned character_size = 14;
    std::optional<Color> text_color;
    std::optional<Color> fill_color;
    UIProgressBarStyle fallback_style;
};

UIProgressBar::UIProgressBar()
    : UIWidget(WidgetType::ProgressBar), impl_(std::make_unique<Impl>()) {
    setSize({180.0f, 18.0f});
}

UIProgressBar::~UIProgressBar() = default;

void UIProgressBar::setRange(float min, float max) {
    if (max < min) {
        std::swap(min, max);
    }
    impl_->min_value = min;
    impl_->max_value = max;
    setValue(impl_->value);
}

float UIProgressBar::minValue() const noexcept { return impl_->min_value; }
float UIProgressBar::maxValue() const noexcept { return impl_->max_value; }

void UIProgressBar::setValue(float value) {
    if (impl_->indeterminate) {
        return;
    }
    impl_->value = std::clamp(value, impl_->min_value, impl_->max_value);
    impl_->display_value = impl_->value;
}

void UIProgressBar::setImmediateValue(float value) {
    impl_->indeterminate = false;
    setValue(value);
}

float UIProgressBar::value() const noexcept { return impl_->value; }

float UIProgressBar::ratio() const noexcept {
    const float span = impl_->max_value - impl_->min_value;
    if (span <= 0.0f) {
        return impl_->indeterminate ? impl_->marquee_phase : 0.0f;
    }
    return (impl_->value - impl_->min_value) / span;
}

void UIProgressBar::setIndeterminate(bool on) {
    impl_->indeterminate = on;
    impl_->marquee_phase = 0.0f;
}

bool UIProgressBar::isIndeterminate() const noexcept {
    return impl_->indeterminate;
}

void UIProgressBar::setShowText(bool show) { impl_->show_text = show; }
bool UIProgressBar::showText() const noexcept { return impl_->show_text; }
void UIProgressBar::setTextFormat(std::string format) {
    impl_->text_format = std::move(format);
}
const String& UIProgressBar::textFormat() const noexcept {
    return impl_->text_format;
}
void UIProgressBar::setLabelText(std::string text) {
    impl_->label_text = std::move(text);
}
const String& UIProgressBar::labelText() const noexcept {
    return impl_->label_text;
}
void UIProgressBar::setCharacterSize(unsigned size) {
    impl_->character_size = size;
}
unsigned UIProgressBar::characterSize() const noexcept {
    return impl_->character_size;
}
void UIProgressBar::setTextColor(Color color) { impl_->text_color = color; }
Color UIProgressBar::textColor() const noexcept {
    return impl_->text_color.value_or(Color::White);
}
void UIProgressBar::setFillColor(Color color) { impl_->fill_color = color; }
Color UIProgressBar::fillColor() const noexcept {
    return impl_->fill_color.value_or(colors::kProgressFill);
}

bool UIProgressBar::processEvent(const Event&) {
    // Progress bars are passive and must not block widgets underneath.
    return false;
}

void UIProgressBar::update(float dt) {
    UIWidget::update(dt);
    if (impl_->indeterminate) {
        impl_->marquee_phase += dt * 0.8f;
        if (impl_->marquee_phase > 1.0f) {
            impl_->marquee_phase -= 1.0f;
        }
    }
}

void UIProgressBar::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const Rect bounds{position(), size()};
    const UIProgressBarStyle* style = styleAs<UIProgressBarStyle>();
    const UIProgressBarStyle& s =
        style != nullptr ? *style : impl_->fallback_style;

    s.trackColor.draw(target, bounds, states);
    float fill_ratio = std::clamp(ratio(), 0.0f, 1.0f);
    if (impl_->indeterminate) {
        const float center = impl_->marquee_phase;
        const float half = 0.25f;
        const float start = std::clamp(center - half, 0.0f, 1.0f);
        const float end = std::clamp(center + half, 0.0f, 1.0f);
        fill_ratio = std::max(0.0f, end - start);
        Rect fill{{bounds.position.x + bounds.size.x * start,
                   bounds.position.y},
                  {bounds.size.x * fill_ratio, bounds.size.y}};
        target.fillRect(fill, impl_->fill_color.value_or(s.fillColor.color()));
    } else if (fill_ratio > 0.0f) {
        Rect fill{bounds.position,
                  {bounds.size.x * fill_ratio, bounds.size.y}};
        target.fillRect(fill, impl_->fill_color.value_or(s.fillColor.color()));
    }

    if (impl_->show_text) {
        const UIManager* ui_manager = manager();
        UiText* text = ui_manager != nullptr ? ui_manager->textRenderer()
                                             : nullptr;
        if (text != nullptr && text->valid()) {
            char buffer[64];
            const String label =
                !impl_->label_text.empty()
                    ? impl_->label_text
                    : (std::snprintf(buffer, sizeof(buffer), "%.0f%%",
                                     fill_ratio * 100.0f),
                       String(buffer));
            TextRunStyle run_style;
            run_style.size = static_cast<int>(impl_->character_size);
            run_style.color = impl_->text_color.value_or(
                s.textColor.value_or(Color::White));
            TextMetrics metrics = text->measure(label, run_style);
            TextDrawCommand command;
            command.text = label;
            command.rect = {{bounds.position.x +
                                 (bounds.size.x - metrics.width) * 0.5f,
                             bounds.position.y +
                                 (bounds.size.y - metrics.height) * 0.5f},
                            {metrics.width, metrics.height}};
            command.style = run_style;
            text->draw(target, command);
        }
    }
}

}  // namespace loom::ui
