#include <loom_ext/ui/widgets/UIRadioButton.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIRadioButtonStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIRadioGroup.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::ui {

struct UIRadioButton::Impl {
    String text;
    unsigned character_size = 14;
    bool checked = false;
    std::shared_ptr<UIRadioGroup> group;
    Signal<bool> toggled;
    UIRadioButtonStyle fallback;
};

UIRadioButton::UIRadioButton(std::shared_ptr<UIRadioGroup> group)
    : UIWidget(WidgetType::RadioButton), impl_(std::make_unique<Impl>()) {
    setSize({160.0f, 24.0f});
    if (group) {
        setGroup(std::move(group));
    }
}

UIRadioButton::~UIRadioButton() {
    if (impl_->group) {
        impl_->group->removeMember(this);
    }
}

void UIRadioButton::setText(const String& text) {
    if (impl_->text == text) {
        return;
    }
    impl_->text = text;
    requestLayout();
}
const String& UIRadioButton::text() const noexcept { return impl_->text; }
void UIRadioButton::setCharacterSize(unsigned size) {
    if (impl_->character_size == size) {
        return;
    }
    impl_->character_size = size;
    requestLayout();
}
unsigned UIRadioButton::characterSize() const noexcept {
    return impl_->character_size;
}

void UIRadioButton::setChecked(bool checked) { impl_->checked = checked; }
bool UIRadioButton::isChecked() const noexcept { return impl_->checked; }

void UIRadioButton::setGroup(std::shared_ptr<UIRadioGroup> group) {
    if (impl_->group == group) {
        return;
    }
    if (impl_->group) {
        impl_->group->removeMember(this);
    }
    impl_->group = std::move(group);
    if (impl_->group) {
        impl_->group->addMember(this);
    }
}

const std::shared_ptr<UIRadioGroup>& UIRadioButton::group() const noexcept {
    return impl_->group;
}

Signal<bool>& UIRadioButton::onToggled() noexcept { return impl_->toggled; }

bool UIRadioButton::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    return processClickEvent(event, [this] {
        impl_->checked = true;
        if (impl_->group) {
            impl_->group->notifyChecked(this);
        }
        impl_->toggled.emit(true);
    });
}

void UIRadioButton::update(float dt) { UIWidget::update(dt); }

Vec2 UIRadioButton::naturalSize() const {
    const UIRadioButtonStyle* style = styleAs<UIRadioButtonStyle>();
    const float indicator =
        style != nullptr ? style->indicatorSize
                         : impl_->fallback.indicatorSize;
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

void UIRadioButton::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const UIRadioButtonStyle* style = styleAs<UIRadioButtonStyle>();
    const UIRadioButtonStyle& s = style != nullptr ? *style : impl_->fallback;
    const Rect content = contentRect();
    const float indicator = s.indicatorSize;
    const Rect circle{{content.position.x,
                       content.position.y +
                           (content.size.y - indicator) * 0.5f},
                      {indicator, indicator}};
    const auto& outline = s.outlines.forState(static_cast<int>(currentState()));
    const Background& indicator_bg =
        impl_->checked ? s.checkedFill
                       : s.selectFillForState(static_cast<int>(currentState()));
    if (indicator_bg.isTexture()) {
        indicator_bg.draw(target, circle, states);
    } else {
        const Color ring = impl_->checked ? s.checkedRing : outline.color;
        const Color fill = indicator_bg.color();
        target.fillRect(circle, ring, indicator * 0.5f);
        const float inner =
            std::max(0.0f, indicator - outline.thickness * 2.0f);
        target.fillRect({{circle.position.x + outline.thickness,
                          circle.position.y + outline.thickness},
                         {inner, inner}},
                        fill, inner * 0.5f);
        if (impl_->checked) {
            const float dot = indicator * 0.36f;
            target.fillRect({{circle.position.x + (indicator - dot) * 0.5f,
                              circle.position.y + (indicator - dot) * 0.5f},
                             {dot, dot}},
                            s.checkedMark, dot * 0.5f);
        }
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
        command.rect = {{circle.right() + s.indicatorGap,
                         content.position.y +
                             (content.size.y - metrics.height) * 0.5f},
                        {metrics.width, metrics.height}};
        command.style = run_style;
        text->draw(target, command);
    }
}

}  // namespace loom::ui
