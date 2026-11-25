#include <loom_ext/ui/widgets/UITabWidget.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UITabWidget::Impl {
    std::vector<String> labels;
    std::vector<std::shared_ptr<UIWidget>> pages;
    int selected = 0;
    TabPosition position = TabPosition::Top;
    Signal<int> tab_changed;
    float tab_height = 28.0f;
};

UITabWidget::UITabWidget()
    : UILayout(WidgetType::TabWidget, 0.0f), impl_(std::make_unique<Impl>()) {
    setSize({420.0f, 280.0f});
}

UITabWidget::~UITabWidget() = default;

void UITabWidget::addTab(const String& label, std::shared_ptr<UIWidget> page) {
    impl_->labels.push_back(label);
    if (page) {
        impl_->pages.push_back(page);
        UILayout::addWidget(page);
        page->setVisible(impl_->pages.size() == 1);
    } else {
        impl_->pages.push_back(nullptr);
    }
}

void UITabWidget::setTabText(int index, const String& label) {
    if (index >= 0 && index < static_cast<int>(impl_->labels.size())) {
        impl_->labels[static_cast<std::size_t>(index)] = label;
    }
}

int UITabWidget::tabCount() const noexcept {
    return static_cast<int>(impl_->labels.size());
}

void UITabWidget::setSelectedIndex(int index) {
    if (impl_->labels.empty()) {
        impl_->selected = 0;
        return;
    }
    impl_->selected = std::clamp(
        index, 0, static_cast<int>(impl_->labels.size()) - 1);
    for (std::size_t i = 0; i < impl_->pages.size(); ++i) {
        if (impl_->pages[i]) {
            impl_->pages[i]->setVisible(
                static_cast<int>(i) == impl_->selected);
        }
    }
    doRelayout();
}

int UITabWidget::selectedIndex() const noexcept { return impl_->selected; }

const String& UITabWidget::selectedTabLabel() const noexcept {
    static const String empty;
    if (impl_->selected < 0 ||
        impl_->selected >= static_cast<int>(impl_->labels.size())) {
        return empty;
    }
    return impl_->labels[static_cast<std::size_t>(impl_->selected)];
}

Signal<int>& UITabWidget::onTabChanged() noexcept {
    return impl_->tab_changed;
}

void UITabWidget::setTabPosition(TabPosition position) {
    impl_->position = position;
    doRelayout();
}

TabPosition UITabWidget::tabPosition() const noexcept {
    return impl_->position;
}

Vec2 UITabWidget::naturalSize() const { return {420.0f, 280.0f}; }

void UITabWidget::doRelayout() {
    const float tab_height = impl_->tab_height;
    for (std::size_t i = 0; i < impl_->pages.size(); ++i) {
        if (!impl_->pages[i]) {
            continue;
        }
        if (impl_->position == TabPosition::Top) {
            impl_->pages[i]->setPosition({0.0f, tab_height});
            impl_->pages[i]->setSize(
                {size().x, std::max(0.0f, size().y - tab_height)});
        } else {
            impl_->pages[i]->setPosition({tab_height, 0.0f});
            impl_->pages[i]->setSize(
                {std::max(0.0f, size().x - tab_height), size().y});
        }
        if (auto* layout = dynamic_cast<UILayout*>(impl_->pages[i].get())) {
            layout->relayout();
        }
    }
}

void UITabWidget::update(float dt) {
    UIWidget::update(dt);
    if (impl_->selected >= 0 &&
        impl_->selected < static_cast<int>(impl_->pages.size())) {
        auto& page = impl_->pages[static_cast<std::size_t>(impl_->selected)];
        if (page && page->isVisible()) {
            page->update(dt);
        }
    }
    doRelayout();
}

bool UITabWidget::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled() || impl_->labels.empty()) {
        return false;
    }
    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        if (!contains(point)) {
            return false;
        }
        const Rect bounds{position(), size()};
        int index = -1;
        if (impl_->position == TabPosition::Top) {
            if (point.y <= bounds.position.y + impl_->tab_height) {
                const float tab_width =
                    bounds.size.x / static_cast<float>(impl_->labels.size());
                index = std::clamp(
                    static_cast<int>((point.x - bounds.position.x) / tab_width),
                    0, static_cast<int>(impl_->labels.size()) - 1);
            }
        } else if (point.x <= bounds.position.x + impl_->tab_height) {
            const float tab_height =
                bounds.size.y / static_cast<float>(impl_->labels.size());
            index = std::clamp(
                static_cast<int>((point.y - bounds.position.y) / tab_height),
                0, static_cast<int>(impl_->labels.size()) - 1);
        }
        if (index >= 0 && index != impl_->selected) {
            impl_->selected = index;
            for (std::size_t i = 0; i < impl_->pages.size(); ++i) {
                if (impl_->pages[i]) {
                    impl_->pages[i]->setVisible(
                        static_cast<int>(i) == index);
                }
            }
            impl_->tab_changed.emit(index);
            doRelayout();
            return true;
        }
    }
    return UILayout::processEvent(event);
}

void UITabWidget::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible() || impl_->labels.empty()) {
        return;
    }
    const Rect bounds{position(), size()};
    const float tab_height = impl_->tab_height;
    const float tab_width =
        impl_->position == TabPosition::Top
            ? bounds.size.x / static_cast<float>(impl_->labels.size())
            : bounds.size.x;
    const float tab_extent =
        impl_->position == TabPosition::Top
            ? tab_height
            : bounds.size.y / static_cast<float>(impl_->labels.size());

    target.fillRect(bounds, Color{24, 26, 34, 255});
    for (int i = 0; i < static_cast<int>(impl_->labels.size()); ++i) {
        Rect tab;
        if (impl_->position == TabPosition::Top) {
            tab = {{bounds.position.x + tab_width * static_cast<float>(i),
                    bounds.position.y},
                   {tab_width, tab_height}};
        } else {
            tab = {{bounds.position.x,
                    bounds.position.y + tab_extent * static_cast<float>(i)},
                   {tab_height, tab_extent}};
        }
        target.fillRect(tab,
                        i == impl_->selected ? Color{60, 90, 150, 255}
                                            : Color{40, 44, 56, 255});
    }

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || !text->valid()) {
        return;
    }
    TextRunStyle style;
    style.size = 13;
    style.color = Color{220, 225, 235, 255};
    for (int i = 0; i < static_cast<int>(impl_->labels.size()); ++i) {
        const TextMetrics metrics =
            text->measure(impl_->labels[static_cast<std::size_t>(i)], style);
        float x = bounds.position.x;
        float y = bounds.position.y;
        if (impl_->position == TabPosition::Top) {
            x += tab_width * static_cast<float>(i) + (tab_width - metrics.width) * 0.5f;
            y += (tab_height - metrics.height) * 0.5f;
        } else {
            x += (tab_height - metrics.width) * 0.5f;
            y += tab_extent * static_cast<float>(i) +
                 (tab_extent - metrics.height) * 0.5f;
        }
        TextDrawCommand command;
        command.text = impl_->labels[static_cast<std::size_t>(i)];
        command.rect = {{std::floor(x), std::floor(y)},
                        {metrics.width, metrics.height}};
        command.style = style;
        text->draw(target, command);
    }

    for (std::size_t i = 0; i < impl_->pages.size(); ++i) {
        if (impl_->pages[i] && impl_->pages[i]->isVisible()) {
            impl_->pages[i]->draw(target, states);
        }
    }
}

}  // namespace loom::ui
