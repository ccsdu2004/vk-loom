#include <loom_ext/ui/widgets/UILabel.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace loom::ui {

struct UILabel::Impl {
    String text;
    unsigned character_size = 16;
    Color text_color{255, 255, 255, 255};
    bool text_color_override = false;
    HAnchor alignment = HAnchor::Left;
    bool wrap_enabled = true;

};

UILabel::UILabel()
    : UIWidget(WidgetType::Label), impl_(std::make_unique<Impl>()) {
    setOwnedDefaultStyle(std::make_unique<UIWidgetStyle>(WidgetType::Label));
}

UILabel::~UILabel() = default;

void UILabel::setText(const String& text) {
    impl_->text = text;
    requestLayout();
}

const String& UILabel::text() const noexcept { return impl_->text; }

void UILabel::setCharacterSize(unsigned size) {
    impl_->character_size = size;
    requestLayout();
}

unsigned UILabel::characterSize() const noexcept {
    return impl_->character_size;
}

void UILabel::setTextColor(Color color) {
    impl_->text_color = color;
    impl_->text_color_override = true;
}

Color UILabel::textColor() const noexcept { return impl_->text_color; }

void UILabel::setAlignment(HAnchor align) { impl_->alignment = align; }

HAnchor UILabel::alignment() const noexcept { return impl_->alignment; }

void UILabel::setWrapEnabled(bool enabled) {
    if (impl_->wrap_enabled == enabled) {
        return;
    }
    impl_->wrap_enabled = enabled;
    requestLayout();
}

bool UILabel::wrapEnabled() const noexcept { return impl_->wrap_enabled; }

void UILabel::update(float dt) {
    UIWidget::update(dt);
}

bool UILabel::processEvent(const Event&) {
    // Labels are passive: they must not consume pointer events or block a
    // sibling/underlying interactive widget.
    return false;
}

void UILabel::draw(RenderTarget& target, RenderStates states) const {
    (void)states;
    const UIManager* ui_manager = manager();
    UiText* text_renderer =
        ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text_renderer == nullptr || !text_renderer->valid() ||
        impl_->text.empty()) {
        return;
    }

    Color color = impl_->text_color;
    if (!impl_->text_color_override) {
        const UIWidgetStyle* style = effectiveStyle();
        color = style != nullptr && style->textColor ? *style->textColor
                                                    : Color::White;
    }

    TextRunStyle run_style;
    run_style.size = static_cast<int>(impl_->character_size);
    run_style.color = color;

    Rect rect = contentRect();
    const TextWrap wrap = impl_->wrap_enabled && rect.size.x > 0.0f
                              ? TextWrap::Character
                              : TextWrap::None;
    const TextMetrics metrics = text_renderer->measure(
        impl_->text, run_style, wrap == TextWrap::None ? 0.0f : rect.size.x,
        wrap);
    if (rect.size.y > 0.0f && metrics.height > 0.0f) {
        rect.position.y += (rect.size.y - metrics.height) * 0.5f;
        rect.size.y = metrics.height;
    }

    TextDrawCommand command;
    command.text = impl_->text;
    command.rect = rect;
    command.style = run_style;
    command.align = impl_->alignment == HAnchor::HCenter
                        ? TextAlign::Center
                        : (impl_->alignment == HAnchor::Right
                               ? TextAlign::Right
                               : TextAlign::Left);
    command.wrap = wrap;
    text_renderer->draw(target, command);
}

Vec2 UILabel::naturalSize() const {
    const UIManager* ui_manager = manager();
    UiText* text_renderer =
        ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text_renderer == nullptr || impl_->text.empty()) {
        return {0.0f, 0.0f};
    }
    TextRunStyle style;
    style.size = static_cast<int>(impl_->character_size);
    const TextMetrics metrics =
        text_renderer->measure(impl_->text, style);
    const Vec2 padding_size = padding();
    return {metrics.width + padding_size.x * 2.0f,
            metrics.height + padding_size.y * 2.0f};
}

Vec2 UILabel::naturalSizeForWidth(float crossSize) const {
    const UIManager* ui_manager = manager();
    UiText* text_renderer =
        ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text_renderer == nullptr || impl_->text.empty() || crossSize <= 0.0f) {
        return naturalSize();
    }
    TextRunStyle style;
    style.size = static_cast<int>(impl_->character_size);
    const Vec2 padding_size = padding();
    const float max_width = std::max(1.0f, crossSize - padding_size.x * 2.0f);
    const TextMetrics metrics = text_renderer->measure(
        impl_->text, style, max_width, TextWrap::Character);
    return {crossSize, metrics.height + padding_size.y * 2.0f};
}

}  // namespace loom::ui
