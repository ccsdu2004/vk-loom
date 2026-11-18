#include <loom_ext/ui/widgets/UIListWidget.h>

#include <loom_ext/ui/layout/UIVBox.h>
#include <loom_ext/ui/widgets/SizePolicy.h>
#include <loom_ext/ui/widgets/UITextButton.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UIListWidget::Impl {
    std::vector<String> items;
    ItemFactory factory;
    std::shared_ptr<UIVBox> box;
    bool dirty = true;
};

UIListWidget::UIListWidget()
    : UIScrollableContainer(WidgetType::List),
      impl_(std::make_unique<Impl>()) {
    setSize({240.0f, 200.0f});
    impl_->box = std::make_shared<UIVBox>(2.0f);
    setContent(impl_->box);
}

UIListWidget::~UIListWidget() = default;

void UIListWidget::setItems(const std::vector<String>& items) {
    if (impl_->items == items) {
        return;
    }
    impl_->items = items;
    impl_->dirty = true;
}

void UIListWidget::addItem(const String& item) {
    impl_->items.push_back(item);
    impl_->dirty = true;
}

void UIListWidget::clear() {
    impl_->items.clear();
    impl_->dirty = true;
}

void UIListWidget::refresh() { impl_->dirty = true; }

void UIListWidget::setItemFactory(ItemFactory factory) {
    impl_->factory = std::move(factory);
    impl_->dirty = true;
}

void UIListWidget::rebuild() {
    if (!impl_->box) {
        return;
    }
    while (!impl_->box->children().empty()) {
        impl_->box->removeChild(*impl_->box->children().back());
    }
    for (std::size_t i = 0; i < impl_->items.size(); ++i) {
        std::shared_ptr<UIWidget> row;
        if (impl_->factory) {
            row = impl_->factory(impl_->items[i], i);
        }
        if (!row) {
            auto button = std::make_shared<UITextButton>();
            button->setText(impl_->items[i]);
            button->setCharacterSize(12);
            button->setAlignment(HAnchor::Left);
            button->setPadding({8.0f, 0.0f});
            button->setSizePolicy(SizePolicy{SizeMode::Percent, SizeMode::Fixed,
                                             100.0f, 24.0f});
            row = std::move(button);
        }
        if (row) {
            impl_->box->addWidget(std::move(row));
        }
    }
    if (auto* ui_manager = manager()) {
        ui_manager->applyWidgetStyle(*impl_->box);
    }
    impl_->box->relayout();
    impl_->dirty = false;
    onChildResized();
}

void UIListWidget::update(float dt) {
    if (impl_->dirty) {
        rebuild();
    }
    UIScrollableContainer::update(dt);
}

Vec2 UIListWidget::naturalSize() const {
    return {240.0f, 200.0f};
}

}  // namespace loom::ui
