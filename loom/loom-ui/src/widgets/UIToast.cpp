#include <loom_ext/ui/widgets/UIToast.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace loom::ui {

struct UIToast::Impl {
    String text;
    ToastOptions options;
    float elapsed = 0.0f;
    bool started = false;
    bool finished = false;
    int character_size = 14;
    float slide = 0.0f;
};

UIToast::UIToast()
    : UIWidget(WidgetType::Toast), impl_(std::make_unique<Impl>()) {
    setPadding({12.0f, 7.0f});
}

UIToast::~UIToast() = default;

void UIToast::configure(String text, ToastOptions options) {
    impl_->text = std::move(text);
    impl_->options = options;
    impl_->elapsed = 0.0f;
    impl_->finished = false;
}

void UIToast::start() {
    impl_->started = true;
    impl_->elapsed = 0.0f;
    impl_->finished = false;
}

bool UIToast::isFinished() const noexcept { return impl_->finished; }

void UIToast::update(float dt) {
    UIWidget::update(dt);
    if (!impl_->started || impl_->finished) {
        return;
    }
    impl_->elapsed += dt;
    const float fade_in = 0.15f;
    const float fade_out = 0.3f;
    const float total = impl_->options.duration + fade_out;
    if (impl_->elapsed >= total) {
        impl_->finished = true;
    }
    const float slide = 10.0f;
    float offset = 0.0f;
    if (impl_->options.animation != ToastAnimation::Fade) {
        if (impl_->elapsed < fade_in) {
            offset = (1.0f - impl_->elapsed / fade_in) *
                     (impl_->options.animation == ToastAnimation::SlideFromTop
                          ? -slide
                          : slide);
        } else if (impl_->elapsed > impl_->options.duration) {
            const float t =
                (impl_->elapsed - impl_->options.duration) / fade_out;
            offset = t * (impl_->options.animation ==
                                  ToastAnimation::SlideFromTop
                              ? -slide
                              : slide);
        }
    }
    impl_->slide = offset;
}

Vec2 UIToast::naturalSize() const {
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || impl_->text.empty()) {
        return {120.0f, 30.0f};
    }
    TextRunStyle style;
    style.size = impl_->character_size;
    const TextMetrics metrics = text->measure(impl_->text, style);
    const Vec2 padding_size = padding();
    return {metrics.width + padding_size.x * 2.0f,
            metrics.height + padding_size.y * 2.0f};
}

void UIToast::draw(RenderTarget& target, RenderStates states) const {
    if (!impl_->started || impl_->finished) {
        return;
    }
    Color background{45, 45, 60, 235};
    Color text_color{220, 220, 230, 255};
    switch (impl_->options.type) {
        case ToastType::Success:
            background = {35, 70, 45, 235};
            text_color = {200, 235, 210, 255};
            break;
        case ToastType::Warning:
            background = {80, 62, 28, 235};
            text_color = {240, 225, 190, 255};
            break;
        case ToastType::Error:
            background = {80, 38, 38, 235};
            text_color = {240, 200, 200, 255};
            break;
        default:
            break;
    }
    float alpha = 1.0f;
    const float fade_in = 0.15f;
    const float fade_out = 0.3f;
    if (impl_->elapsed < fade_in) {
        alpha = impl_->elapsed / fade_in;
    } else if (impl_->elapsed > impl_->options.duration) {
        alpha = 1.0f -
                (impl_->elapsed - impl_->options.duration) / fade_out;
    }
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    background.a = static_cast<std::uint8_t>(
        static_cast<float>(background.a) * alpha);
    text_color.a = static_cast<std::uint8_t>(
        static_cast<float>(text_color.a) * alpha);

    Rect bounds{position(), size()};
    bounds.position.y += impl_->slide;
    const UIWidgetStyle* widget_style = effectiveStyle();
    const bool textured =
        widget_style != nullptr && widget_style->normal.isTexture();
    if (textured) {
        widget_style->normal.draw(target, bounds, states);
        text_color = Color{26, 36, 56, 255};
    } else {
        target.fillRect(bounds, background, 4.0f);
    }

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || !text->valid() || impl_->text.empty()) {
        return;
    }
    TextRunStyle style;
    style.size = impl_->character_size;
    style.color = text_color;
    const TextMetrics metrics = text->measure(impl_->text, style);
    TextDrawCommand command;
    command.text = impl_->text;
    command.rect = {{bounds.position.x +
                         (bounds.size.x - metrics.width) * 0.5f,
                     bounds.position.y +
                         (bounds.size.y - metrics.height) * 0.5f},
                    {metrics.width, metrics.height}};
    command.style = style;
    text->draw(target, command);
}

}  // namespace loom::ui
