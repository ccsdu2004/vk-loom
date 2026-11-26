#include <loom_ext/ui/widgets/UITextButton.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace loom::ui {

struct UITextButton::Impl {
    String text;
    unsigned character_size = 16;
    Color text_color{255, 255, 255, 255};
    bool text_color_override = false;
    HAnchor alignment = HAnchor::HCenter;
    Signal<> on_click;
    Signal<> on_pressed;
    Signal<> on_right_click;
};

UITextButton::UITextButton()
    : UIWidget(WidgetType::Button), impl_(std::make_unique<Impl>()) {}

UITextButton::~UITextButton() = default;

void UITextButton::setText(const String& text) {
    if (impl_->text == text) {
        return;
    }
    impl_->text = text;
    requestLayout();
}

const String& UITextButton::text() const noexcept { return impl_->text; }

void UITextButton::setCharacterSize(unsigned size) {
    if (impl_->character_size == size) {
        return;
    }
    impl_->character_size = size;
    requestLayout();
}

unsigned UITextButton::characterSize() const noexcept {
    return impl_->character_size;
}

void UITextButton::setTextColor(Color color) {
    impl_->text_color = color;
    impl_->text_color_override = true;
}

Color UITextButton::textColor() const noexcept { return impl_->text_color; }

void UITextButton::setAlignment(HAnchor align) { impl_->alignment = align; }

HAnchor UITextButton::alignment() const noexcept {
    return impl_->alignment;
}

Signal<>& UITextButton::onClick() noexcept { return impl_->on_click; }
Signal<>& UITextButton::onPressed() noexcept { return impl_->on_pressed; }
Signal<>& UITextButton::onRightClick() noexcept {
    return impl_->on_right_click;
}

bool UITextButton::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }

    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Right) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        if (contains(point)) {
            impl_->on_right_click.emit();
            return true;
        }
    }

    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        if (contains(point)) {
            impl_->on_pressed.emit();
        }
    }

    return processClickEvent(event, [this] { impl_->on_click.emit(); });
}

void UITextButton::update(float dt) { UIWidget::update(dt); }

void UITextButton::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    target.pushTransform(getHoverTransform());
    UIWidget::draw(target, states);

    if (!impl_->text.empty()) {
        const UIManager* ui_manager = manager();
        UiText* text = ui_manager != nullptr ? ui_manager->textRenderer()
                                             : nullptr;
        if (text != nullptr && text->valid()) {
            Color color = impl_->text_color;
            if (!impl_->text_color_override) {
                if (const auto* style = styleAs<UIButtonStyle>()) {
                    color = style->textForState(
                        static_cast<int>(currentState()));
                }
            }
            TextRunStyle run_style;
            run_style.size = static_cast<int>(impl_->character_size);
            run_style.color = color;
            const TextMetrics metrics =
                text->measure(impl_->text, run_style);
            const Rect content = contentRect();
            const float x =
                impl_->alignment == HAnchor::Left
                    ? content.position.x
                    : (impl_->alignment == HAnchor::Right
                           ? content.right() - metrics.width
                           : content.position.x +
                                 (content.size.x - metrics.width) * 0.5f);
            const float y =
                content.position.y +
                (content.size.y - metrics.height) * 0.5f;

            TextDrawCommand command;
            command.text = impl_->text;
            command.rect = {{std::floor(x), std::floor(y)},
                            {metrics.width, metrics.height}};
            command.style = run_style;
            command.align = TextAlign::Left;
            text->draw(target, command);
        }
    }
    target.popTransform();
}

Vec2 UITextButton::naturalSize() const {
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer()
                                         : nullptr;
    if (text == nullptr || impl_->text.empty()) {
        return {0.0f, 0.0f};
    }
    TextRunStyle style;
    style.size = static_cast<int>(impl_->character_size);
    const TextMetrics metrics = text->measure(impl_->text, style);
    const Vec2 padding_size = padding();
    return {metrics.width + padding_size.x * 2.0f,
            metrics.height + padding_size.y * 2.0f};
}

}  // namespace loom::ui
