#include <loom_ext/ui/widgets/UICheckBox.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UICheckBoxStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>

namespace loom::ui {

struct UICheckBox::Impl {
    String text;
    unsigned character_size = 14;
    bool checked = false;
    Signal<bool> toggled;
    UICheckBoxStyle fallback;
};

UICheckBox::UICheckBox()
    : UIWidget(WidgetType::CheckBox), impl_(std::make_unique<Impl>()) {
    setSize({160.0f, 24.0f});
}

UICheckBox::~UICheckBox() = default;

void UICheckBox::setText(const String& text) {
    if (impl_->text == text) {
        return;
    }
    impl_->text = text;
    requestLayout();
}
const String& UICheckBox::text() const noexcept { return impl_->text; }
void UICheckBox::setCharacterSize(unsigned size) {
    if (impl_->character_size == size) {
        return;
    }
    impl_->character_size = size;
    requestLayout();
}
unsigned UICheckBox::characterSize() const noexcept {
    return impl_->character_size;
}
void UICheckBox::setChecked(bool checked) { impl_->checked = checked; }
bool UICheckBox::isChecked() const noexcept { return impl_->checked; }
Signal<bool>& UICheckBox::onToggled() noexcept { return impl_->toggled; }

bool UICheckBox::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    return processClickEvent(event, [this] {
        impl_->checked = !impl_->checked;
        impl_->toggled.emit(impl_->checked);
    });
}

void UICheckBox::update(float dt) { UIWidget::update(dt); }

Vec2 UICheckBox::naturalSize() const {
    const UICheckBoxStyle* style = styleAs<UICheckBoxStyle>();
    const float indicator =
        style != nullptr ? style->indicatorSize : impl_->fallback.indicatorSize;
    const float gap =
        style != nullptr ? style->indicatorGap : impl_->fallback.indicatorGap;
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    float text_width = 0.0f;
    if (text != nullptr && !impl_->text.empty()) {
        TextRunStyle run_style;
        run_style.size = static_cast<int>(impl_->character_size);
        text_width = text->measure(impl_->text, run_style).width;
    }
    const Vec2 padding_size = padding();
    return {indicator + gap + text_width + padding_size.x * 2.0f,
            std::max(indicator, 20.0f) + padding_size.y * 2.0f};
}

void UICheckBox::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const UICheckBoxStyle* style = styleAs<UICheckBoxStyle>();
    const UICheckBoxStyle& s = style != nullptr ? *style : impl_->fallback;
    const Rect content = contentRect();
    const float indicator = s.indicatorSize;
    const Rect box{{content.position.x,
                    content.position.y + (content.size.y - indicator) * 0.5f},
                   {indicator, indicator}};

    const auto& outline = s.outlines.forState(static_cast<int>(currentState()));
    const Background& fill = s.selectFillForState(static_cast<int>(currentState()));
    const Background& indicator_bg = impl_->checked ? s.checkedFill : fill;
    if (indicator_bg.isTexture()) {
        indicator_bg.draw(target, box, states);
    } else if (impl_->checked) {
        target.fillRect(box, s.checkedFill.color(), s.cornerRadius);
        target.fillRect({{box.position.x + indicator * 0.28f,
                          box.position.y + indicator * 0.28f},
                         {indicator * 0.44f, indicator * 0.44f}},
                        s.checkedMark, s.cornerRadius * 0.5f);
    } else {
        target.fillRect(box, fill.color(), s.cornerRadius);
    }
    if (!indicator_bg.isTexture() && outline.thickness > 0.0f) {
        const Color color = impl_->checked ? s.checkedRing : outline.color;
        target.fillRect({{box.position.x, box.position.y},
                         {box.size.x, outline.thickness}},
                        color);
        target.fillRect({{box.position.x, box.bottom() - outline.thickness},
                         {box.size.x, outline.thickness}},
                        color);
        target.fillRect({{box.position.x, box.position.y},
                         {outline.thickness, box.size.y}},
                        color);
        target.fillRect({{box.right() - outline.thickness, box.position.y},
                         {outline.thickness, box.size.y}},
                        color);
    }

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text != nullptr && text->valid() && !impl_->text.empty()) {
        TextRunStyle run_style;
        run_style.size = static_cast<int>(impl_->character_size);
        run_style.color = s.textForState(static_cast<int>(currentState()));
        TextMetrics metrics = text->measure(impl_->text, run_style);
        TextDrawCommand command;
        command.text = impl_->text;
        command.rect = {{box.right() + s.indicatorGap,
                         content.position.y +
                             (content.size.y - metrics.height) * 0.5f},
                        {metrics.width, metrics.height}};
        command.style = run_style;
        text->draw(target, command);
    }
}

}  // namespace loom::ui
