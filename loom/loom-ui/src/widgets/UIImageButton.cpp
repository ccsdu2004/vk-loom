#include <loom_ext/ui/widgets/UIImageButton.h>

#include <loom_ext/ui/UiResourceRegistry.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace loom::ui {

struct UIImageButton::Impl {
    std::string icon_key;
    TextureHandle texture;
    Vec2 texture_size{0.0f, 0.0f};
    String text;
    unsigned character_size = 11;
    Signal<> on_click;
    UIButtonStyle fallback{WidgetType::ImageButton};
};

UIImageButton::UIImageButton()
    : UIWidget(WidgetType::ImageButton), impl_(std::make_unique<Impl>()) {
    setSize({48.0f, 48.0f});
}

UIImageButton::~UIImageButton() = default;

void UIImageButton::setIcon(const std::string& textureKey) {
    if (impl_->icon_key == textureKey) {
        return;
    }
    impl_->icon_key = textureKey;
    impl_->texture = {};
    impl_->texture_size = {0.0f, 0.0f};
    requestLayout();
}

void UIImageButton::setText(String text) {
    if (impl_->text == text) {
        return;
    }
    impl_->text = std::move(text);
    requestLayout();
}

void UIImageButton::setCharacterSize(unsigned size) {
    if (impl_->character_size == size) {
        return;
    }
    impl_->character_size = size;
    requestLayout();
}
unsigned UIImageButton::characterSize() const noexcept {
    return impl_->character_size;
}

Signal<>& UIImageButton::onClick() noexcept { return impl_->on_click; }

bool UIImageButton::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    return processClickEvent(event, [this] { impl_->on_click.emit(); });
}

void UIImageButton::update(float dt) {
    UIWidget::update(dt);
    if (!impl_->texture && !impl_->icon_key.empty()) {
        const UIManager* ui_manager = manager();
        const UiResourceRegistry* registry =
            ui_manager != nullptr ? ui_manager->resourceRegistry() : nullptr;
        if (registry != nullptr) {
            impl_->texture =
                registry->texture(impl_->icon_key, &impl_->texture_size);
            if (impl_->texture) {
                requestLayout();
            }
        }
    }
}

void UIImageButton::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    target.pushTransform(getHoverTransform());
    UIWidget::draw(target, states);

    if (impl_->texture) {
        const Rect content = contentRect();
        Rect icon = content;
        if (impl_->texture_size.x > 0.0f && impl_->texture_size.y > 0.0f) {
            const float scale =
                std::min(content.size.x / impl_->texture_size.x,
                         content.size.y / impl_->texture_size.y);
            const Vec2 size = impl_->texture_size * scale;
            icon = {{content.position.x + (content.size.x - size.x) * 0.5f,
                     content.position.y + (content.size.y - size.y) * 0.5f},
                    size};
        }
        target.drawTexture(icon, impl_->texture, {{0.0f, 0.0f}, {1.0f, 1.0f}},
                           Color::White);
    }

    if (!impl_->text.empty()) {
        const UIManager* ui_manager = manager();
        UiText* text = ui_manager != nullptr ? ui_manager->textRenderer()
                                             : nullptr;
        if (text != nullptr && text->valid()) {
            const UIButtonStyle* style = styleAs<UIButtonStyle>();
            const UIButtonStyle& s = style != nullptr ? *style
                                                       : impl_->fallback;
            TextRunStyle run_style;
            run_style.size = static_cast<int>(impl_->character_size);
            run_style.color = s.textForState(static_cast<int>(currentState()));
            TextMetrics metrics = text->measure(impl_->text, run_style);
            const Rect content = contentRect();
            TextDrawCommand command;
            command.text = impl_->text;
            command.rect = {{content.position.x +
                                 (content.size.x - metrics.width) * 0.5f,
                             content.bottom() - metrics.height - 2.0f},
                            {metrics.width, metrics.height}};
            command.style = run_style;
            text->draw(target, command);
        }
    }
    target.popTransform();
}

Vec2 UIImageButton::naturalSize() const {
    if (impl_->texture_size.x > 0.0f && impl_->texture_size.y > 0.0f) {
        return impl_->texture_size;
    }
    return {48.0f, 48.0f};
}

}  // namespace loom::ui
