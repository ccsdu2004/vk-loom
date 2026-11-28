#include <loom_ext/ui/widgets/UIComboBox.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/layout/UIVBox.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/widgets/SizePolicy.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UITextButton.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UIComboBox::Impl {
    std::vector<String> items;
    int selected = -1;
    UIManager* manager = nullptr;
    Signal<int> selection_changed;
    float item_height = 26.0f;
    HAnchor alignment = HAnchor::Left;
    bool open = false;
    UIWidget* popup = nullptr;
};

UIComboBox::UIComboBox()
    : UIWidget(WidgetType::ComboBox), impl_(std::make_unique<Impl>()) {
    setSize({180.0f, 30.0f});
}

UIComboBox::~UIComboBox() {
    if (impl_ && impl_->manager) {
        close();
    }
}

void UIComboBox::setUIManager(UIManager* manager) noexcept {
    impl_->manager = manager;
}

void UIComboBox::setItems(const std::vector<String>& items) {
    impl_->items = items;
    impl_->selected = impl_->items.empty() ? -1 : 0;
}

void UIComboBox::addItem(const String& item) {
    impl_->items.push_back(item);
    if (impl_->selected < 0) {
        impl_->selected = 0;
    }
}

void UIComboBox::clear() {
    impl_->items.clear();
    impl_->selected = -1;
}

int UIComboBox::selectedIndex() const noexcept { return impl_->selected; }

void UIComboBox::setSelectedIndex(int index) {
    if (impl_->items.empty()) {
        impl_->selected = -1;
        return;
    }
    impl_->selected = std::clamp(index, 0,
                                 static_cast<int>(impl_->items.size()) - 1);
}

const String& UIComboBox::currentText() const noexcept {
    static const String empty;
    if (impl_->selected < 0 ||
        impl_->selected >= static_cast<int>(impl_->items.size())) {
        return empty;
    }
    return impl_->items[static_cast<std::size_t>(impl_->selected)];
}

Signal<int>& UIComboBox::onSelectionChanged() noexcept {
    return impl_->selection_changed;
}

void UIComboBox::open() {
    if (impl_->manager == nullptr || impl_->items.empty() || impl_->open) {
        return;
    }
    const Color background{28, 31, 40, 255};
    const Color hover{48, 62, 88, 255};
    const Color pressed{60, 90, 150, 255};

    auto popup = std::make_shared<UIVBox>(0.0f);
    popup->setSize({size().x,
                    static_cast<float>(impl_->items.size()) *
                        impl_->item_height});
    popup->setDrawBackground(true);

    std::vector<std::shared_ptr<UITextButton>> buttons;
    buttons.reserve(impl_->items.size());
    for (std::size_t i = 0; i < impl_->items.size(); ++i) {
        auto button = std::make_shared<UITextButton>();
        button->setText(impl_->items[i]);
        button->setCharacterSize(14);
        button->setAlignment(HAnchor::Left);
        button->setPadding({8.0f, 0.0f});
        button->setSizePolicy(SizePolicy{SizeMode::Percent, SizeMode::Fixed,
                                         100.0f, impl_->item_height});
        const int index = static_cast<int>(i);
        button->onClick().connect([this, index] {
            setSelectedIndex(index);
            impl_->selection_changed.emit(index);
            close();
        });
        popup->addWidget(button);
        buttons.push_back(std::move(button));
    }

    const Vec2 origin = position();
    popup->setPosition({origin.x, origin.y + size().y});
    popup->relayout();
    impl_->manager->setPopup(popup);

    auto popup_style = std::make_unique<UIWidgetStyle>(WidgetType::Box);
    popup_style->normal = Background(background);
    popup_style->hover = Background(background);
    popup_style->pressed = Background(background);
    popup->setOwnedDefaultStyle(std::move(popup_style));

    for (auto& button : buttons) {
        auto item_style =
            std::make_unique<UIButtonStyle>(WidgetType::Button);
        item_style->normal = Background(background);
        item_style->hover = Background(hover);
        item_style->pressed = Background(pressed);
        item_style->disabled = Background(background);
        item_style->normalText = Color{214, 220, 232, 255};
        item_style->hoverText = Color{255, 255, 255, 255};
        item_style->pressedText = Color{255, 255, 255, 255};
        item_style->disabledText = Color{150, 156, 170, 255};
        button->setOwnedDefaultStyle(std::move(item_style));
    }

    impl_->popup = popup.get();
    impl_->open = true;
}

void UIComboBox::close() {
    if (impl_->manager != nullptr && impl_->popup != nullptr &&
        impl_->manager->popupWidget() == impl_->popup) {
        impl_->manager->closePopup();
    }
    impl_->popup = nullptr;
    impl_->open = false;
}

bool UIComboBox::isPopupOpen() const noexcept {
    return impl_->open && impl_->manager != nullptr &&
           impl_->popup != nullptr &&
           impl_->manager->popupWidget() == impl_->popup;
}

void UIComboBox::setItemHeight(float height) noexcept {
    impl_->item_height = std::max(18.0f, height);
}

float UIComboBox::itemHeight() const noexcept { return impl_->item_height; }

void UIComboBox::setAlignment(HAnchor align) noexcept {
    impl_->alignment = align;
}

HAnchor UIComboBox::alignment() const noexcept { return impl_->alignment; }

void UIComboBox::update(float dt) {
    UIWidget::update(dt);
    if (impl_->open && impl_->manager != nullptr &&
        impl_->manager->popupWidget() != impl_->popup) {
        impl_->open = false;
        impl_->popup = nullptr;
    }
}

bool UIComboBox::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        if (contains(point)) {
            if (impl_->open) {
                close();
            } else {
                open();
            }
            return true;
        }
    }
    return false;
}

void UIComboBox::handleManagerDestroyed() { impl_->manager = nullptr; }

void UIComboBox::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    (void)states;
    UIWidget::draw(target, RenderStates::Default);

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || !text->valid()) {
        return;
    }
    const Rect content = contentRect();
    const String& label = currentText();
    const String shown = label.empty() ? String{"Select..."} : label;
    TextRunStyle style;
    style.size = 14;
    style.color = label.empty() ? Color{140, 146, 160, 255}
                                : Color{220, 225, 235, 255};
    const TextMetrics metrics = text->measure(shown, style);
    float x = content.position.x;
    if (impl_->alignment == HAnchor::HCenter) {
        x += (content.size.x - metrics.width) * 0.5f;
    } else if (impl_->alignment == HAnchor::Right) {
        x += content.size.x - metrics.width;
    }
    TextDrawCommand command;
    command.text = shown;
    command.rect = {{std::floor(x),
                     content.position.y +
                         (content.size.y - metrics.height) * 0.5f},
                    {metrics.width, metrics.height}};
    command.style = style;
    text->draw(target, command);

    const float arrow_x = content.right() - 10.0f;
    const float arrow_y = content.position.y + content.size.y * 0.5f;
    target.fillRect({{arrow_x - 3.0f, arrow_y - 1.0f}, {6.0f, 2.0f}},
                    Color{200, 205, 215, 255});
}

}  // namespace loom::ui
