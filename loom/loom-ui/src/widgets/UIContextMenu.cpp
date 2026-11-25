#include <loom_ext/ui/widgets/UIContextMenu.h>

#include <loom_ext/ui/layout/UIVBox.h>
#include <loom_ext/ui/widgets/SizePolicy.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UITextButton.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UIContextMenu::Impl {
    struct Item {
        std::string label;
        std::function<void()> on_click;
    };
    std::vector<Item> items;
    float item_height = 26.0f;
    float width = 170.0f;
};

UIContextMenu::UIContextMenu()
    : UIPanel(), impl_(std::make_unique<Impl>()) {
    setDraggable(false);
    setTitle("");
    setAutoFitContent(true);
    setVisible(false);
}

UIContextMenu::~UIContextMenu() = default;

void UIContextMenu::addItem(const std::string& label,
                            std::function<void()> on_click) {
    impl_->items.push_back({label, std::move(on_click)});
}

void UIContextMenu::clearItems() { impl_->items.clear(); }

bool UIContextMenu::empty() const noexcept { return impl_->items.empty(); }

void UIContextMenu::showAt(float x, float y) {
    if (impl_->items.empty()) {
        return;
    }
    auto box = std::make_shared<UIVBox>(2.0f);
    box->setPadding({0.0f, 0.0f});
    for (auto& item : impl_->items) {
        auto button = std::make_shared<UITextButton>();
        button->setText(item.label);
        button->setCharacterSize(14);
        button->setAlignment(HAnchor::Left);
        button->setPadding({8.0f, 0.0f});
        button->setSizePolicy(SizePolicy{SizeMode::Fixed, SizeMode::Fixed,
                                         impl_->width, impl_->item_height});
        auto callback = item.on_click;
        button->onClick().connect([this, callback] {
            setVisible(false);
            if (callback) {
                callback();
            }
        });
        box->addWidget(std::move(button));
    }
    setContent(box);
    setSize({impl_->width + 8.0f,
             impl_->item_height * static_cast<float>(impl_->items.size()) +
                 titleBarHeight() + 8.0f});
    setPosition({x, y});
    setVisible(true);
    if (auto* ui_manager = manager()) {
        if (auto self = weak_from_this().lock()) {
            ui_manager->setPopup(std::static_pointer_cast<UIWidget>(self));
        }
    }
}

void UIContextMenu::hide() {
    if (auto* ui_manager = manager();
        ui_manager != nullptr && ui_manager->popupWidget() == this) {
        ui_manager->closePopup();
    }
    setVisible(false);
}

void UIContextMenu::setItemHeight(float height) {
    impl_->item_height = std::max(18.0f, height);
}

float UIContextMenu::itemHeight() const noexcept {
    return impl_->item_height;
}

void UIContextMenu::setMenuWidth(float width) {
    impl_->width = std::max(80.0f, width);
}

float UIContextMenu::menuWidth() const noexcept { return impl_->width; }

void UIContextMenu::update(float dt) { UIPanel::update(dt); }

}  // namespace loom::ui
