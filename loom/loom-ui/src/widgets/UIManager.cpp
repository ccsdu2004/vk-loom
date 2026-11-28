#include <loom_ext/ui/widgets/UIManager.h>

#include <loom_ext/ui/UiResourceRegistry.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/layout/UILayout.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/style/UICheckBoxStyle.h>
#include <loom_ext/ui/style/UILineEditStyle.h>
#include <loom_ext/ui/style/UILineStyle.h>
#include <loom_ext/ui/style/UIProgressBarStyle.h>
#include <loom_ext/ui/style/UIRadioButtonStyle.h>
#include <loom_ext/ui/style/UIScrollBarStyle.h>
#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/style/UISliderStyle.h>
#include <loom_ext/ui/style/UIPanelStyle.h>
#include <loom_ext/ui/style/UIPictureStyle.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom::ui {

struct UIManager::Impl {
    std::unordered_map<int, std::unique_ptr<UIWidgetStyle>> styleOverrides_;
    std::unordered_map<int, std::unique_ptr<UIWidgetStyle>> defaultStyles_;
    mutable std::vector<std::shared_ptr<UIWidget>> rootWidgets_;
    Vec2 cachedParentSize_{0.0f, 0.0f};

    mutable unsigned long frameSeq_ = 0;
    mutable unsigned long lastSortedFrame_ = ~0ul;
    mutable bool rootsMutated_ = true;

    UIWidget* focusedWidget_ = nullptr;
    UIManager::FocusChangedCallback focusChangedCb_;

    UIWidget* popupWidget_ = nullptr;
    std::weak_ptr<UIWidget> activeWidget_;
    std::vector<std::shared_ptr<UIToast>> toasts_;
    UiResourceRegistry* resource_registry = nullptr;
    UiText* text_renderer = nullptr;

    Impl() { initDefaults(); }

    void initDefaults() {
        // P1 uses the base style for every type. Concrete per-widget
        // styles are ported with their widgets in P2/P3.
        const WidgetType types[] = {
            WidgetType::Label,       WidgetType::Button,
            WidgetType::ImageButton, WidgetType::ProgressBar,
            WidgetType::Slider,      WidgetType::ScrollBar,
            WidgetType::Table,       WidgetType::Panel,
            WidgetType::Line,        WidgetType::Box,
            WidgetType::MiniMap,     WidgetType::StatsPanel,
            WidgetType::BattleResult, WidgetType::Picture,
            WidgetType::SegmentedControl, WidgetType::TilePalette,
            WidgetType::Spacer,      WidgetType::List,
            WidgetType::TabWidget,   WidgetType::CheckBox,
            WidgetType::RadioButton, WidgetType::LineEdit,
            WidgetType::Toast,       WidgetType::Tree,
            WidgetType::ComboBox,    WidgetType::CardItem,
            WidgetType::AttributeChart,
        };
        for (WidgetType type : types) {
            if (type == WidgetType::Button ||
                type == WidgetType::ImageButton) {
                defaultStyles_[static_cast<int>(type)] =
                    UIButtonStyle::makeDefault(type);
            } else if (type == WidgetType::Picture) {
                defaultStyles_[static_cast<int>(type)] =
                    UIPictureStyle::makeDefault();
            } else if (type == WidgetType::Panel) {
                defaultStyles_[static_cast<int>(type)] =
                    UIPanelStyle::makeDefault();
            } else if (type == WidgetType::Slider) {
                defaultStyles_[static_cast<int>(type)] =
                    UISliderStyle::makeDefault();
            } else if (type == WidgetType::ScrollBar) {
                defaultStyles_[static_cast<int>(type)] =
                    UIScrollBarStyle::makeDefault();
            } else if (type == WidgetType::ProgressBar) {
                defaultStyles_[static_cast<int>(type)] =
                    UIProgressBarStyle::makeDefault();
            } else if (type == WidgetType::CheckBox) {
                defaultStyles_[static_cast<int>(type)] =
                    UICheckBoxStyle::makeDefault();
            } else if (type == WidgetType::RadioButton) {
                defaultStyles_[static_cast<int>(type)] =
                    UIRadioButtonStyle::makeDefault();
            } else if (type == WidgetType::SegmentedControl ||
                       type == WidgetType::TabWidget) {
                defaultStyles_[static_cast<int>(type)] =
                    UIButtonStyle::makeDefault(type);
            } else if (type == WidgetType::Line) {
                defaultStyles_[static_cast<int>(type)] =
                    UILineStyle::makeDefault();
            } else if (type == WidgetType::LineEdit) {
                defaultStyles_[static_cast<int>(type)] =
                    UILineEditStyle::makeDefault();
            } else {
                defaultStyles_[static_cast<int>(type)] =
                    std::make_unique<UIWidgetStyle>(type);
            }
        }
    }

    const UIWidgetStyle* resolve(WidgetType type) const {
        const auto override_it = styleOverrides_.find(static_cast<int>(type));
        if (override_it != styleOverrides_.end()) {
            return override_it->second.get();
        }
        const auto default_it = defaultStyles_.find(static_cast<int>(type));
        return default_it != defaultStyles_.end() ? default_it->second.get()
                                                  : nullptr;
    }

    void injectStyle(UIWidget& widget) const {
        if (const UIWidgetStyle* style = resolve(widget.widgetType())) {
            widget.setManagerDefaultStyle(style);
        }
    }

    void injectStyleRecursive(UIWidget& widget) const {
        injectStyle(widget);
        if (auto* container = dynamic_cast<UILayout*>(&widget)) {
            for (UIWidget* child : container->children()) {
                injectStyleRecursive(*child);
            }
        }
    }

    void notifyThemeUpdatedRecursive(UIWidget& widget) const {
        widget.onThemeUpdated();
        if (auto* container = dynamic_cast<UILayout*>(&widget)) {
            for (UIWidget* child : container->children()) {
                notifyThemeUpdatedRecursive(*child);
            }
        }
    }

    void sortRoots() const {
        if (!rootsMutated_ && lastSortedFrame_ == frameSeq_) {
            return;
        }
        rootsMutated_ = false;
        lastSortedFrame_ = frameSeq_;
        std::stable_sort(
            rootWidgets_.begin(), rootWidgets_.end(),
            [](const std::shared_ptr<UIWidget>& a,
               const std::shared_ptr<UIWidget>& b) {
                return a->zOrder() < b->zOrder();
            });
    }

    void notifyManagerDestroyed(UIWidget& widget) {
        widget.handleManagerDestroyed();
        if (auto* container = dynamic_cast<UILayout*>(&widget)) {
            for (UIWidget* child : container->children()) {
                notifyManagerDestroyed(*child);
            }
        }
    }
};

UIManager::UIManager() : impl_(std::make_unique<Impl>()) {}

UIManager::~UIManager() {
    impl_->popupWidget_ = nullptr;
    impl_->activeWidget_.reset();
    for (auto& root : impl_->rootWidgets_) {
        impl_->notifyManagerDestroyed(*root);
    }
}

void UIManager::setWidgetStyle(WidgetType type,
                               std::unique_ptr<UIWidgetStyle> style) {
    impl_->styleOverrides_[static_cast<int>(type)] = std::move(style);
    for (auto& root : impl_->rootWidgets_) {
        impl_->injectStyleRecursive(*root);
        impl_->notifyThemeUpdatedRecursive(*root);
    }
}

const UIWidgetStyle* UIManager::widgetStyle(WidgetType type) const {
    return impl_->resolve(type);
}

void UIManager::removeWidget(UIWidget& widget) {
    if (impl_->focusedWidget_ == &widget) {
        setFocus(nullptr);
    }
    if (impl_->popupWidget_ == &widget) {
        impl_->popupWidget_ = nullptr;
    }
    if (impl_->activeWidget_.lock().get() == &widget) {
        impl_->activeWidget_.reset();
    }
    impl_->toasts_.erase(
        std::remove_if(impl_->toasts_.begin(), impl_->toasts_.end(),
                       [&widget](const std::shared_ptr<UIToast>& toast) {
                           return toast.get() == &widget;
                       }),
        impl_->toasts_.end());

    for (auto it = impl_->rootWidgets_.begin(); it != impl_->rootWidgets_.end();
         ++it) {
        if (it->get() == &widget) {
            impl_->rootWidgets_.erase(it);
            impl_->rootsMutated_ = true;
            return;
        }
    }
    for (auto& root : impl_->rootWidgets_) {
        if (auto* container = dynamic_cast<UILayout*>(root.get())) {
            if (container->removeChild(widget)) {
                return;
            }
        }
    }
}

void UIManager::clear() {
    impl_->focusedWidget_ = nullptr;
    impl_->popupWidget_ = nullptr;
    impl_->activeWidget_.reset();
    impl_->rootWidgets_.clear();
    impl_->toasts_.clear();
    impl_->rootsMutated_ = true;
    impl_->cachedParentSize_ = {0.0f, 0.0f};
}

void UIManager::update(float dt) {
    ++impl_->frameSeq_;
    impl_->sortRoots();
    for (int i = 0; i < static_cast<int>(impl_->rootWidgets_.size()); ++i) {
        if (impl_->rootWidgets_[i]) {
            impl_->rootWidgets_[i]->update(dt);
        }
    }

    for (std::size_t i = 0; i < impl_->toasts_.size();) {
        if (impl_->toasts_[i]->isFinished()) {
            removeWidget(*impl_->toasts_[i]);
        } else {
            ++i;
        }
    }
    if (!impl_->toasts_.empty() && impl_->cachedParentSize_.x > 0.0f) {
        float y = 0.0f;
        for (auto& toast : impl_->toasts_) {
            toast->setSize(toast->naturalSize());
            const Vec2 size = toast->size();
            const float offset_y = y > 0.0f ? 6.0f : 0.0f;
            toast->setPosition(
                {(impl_->cachedParentSize_.x - size.x) * 0.5f, y + offset_y});
            y += size.y + offset_y;
        }
    }
}

std::size_t UIManager::toastCount() const noexcept {
    return impl_->toasts_.size();
}

void UIManager::showToast(const String& text, const ToastOptions& opts) {
    auto toast = std::make_shared<UIToast>();
    toast->configure(text, opts);
    UIToast* raw = toast.get();
    addWidget(std::move(toast));
    raw->setZOrder(std::numeric_limits<int>::max());
    raw->setSize(raw->naturalSize());
    raw->start();
    impl_->toasts_.push_back(
        std::static_pointer_cast<UIToast>(impl_->rootWidgets_.back()));
    while (impl_->toasts_.size() >
           static_cast<std::size_t>(sizes::kToastMaxStack)) {
        removeWidget(*impl_->toasts_.front());
    }
    const Vec2 ui = impl_->cachedParentSize_;
    if (ui.x > 0.0f) {
        const Vec2 size = raw->size();
        float y = opts.offset.y;
        if (opts.animation == ToastAnimation::SlideFromBottom) {
            y = ui.y - opts.offset.y - size.y;
        }
        raw->setPosition({(ui.x - size.x) * 0.5f + opts.offset.x, y});
    }
}

bool UIManager::processEvent(const Event& event) {
    if (impl_->cachedParentSize_.x > 0.0f) {
        applyLayout(impl_->cachedParentSize_);
    }
    impl_->sortRoots();

    if (impl_->popupWidget_) {
        const bool is_mouse =
            event.is<Event::MouseButtonPressed>() ||
            event.is<Event::MouseButtonReleased>() ||
            event.is<Event::MouseMoved>() ||
            event.is<Event::MouseWheelScrolled>();
        if (is_mouse) {
            if (const auto* button = event.getIf<Event::MouseButtonPressed>();
                button && button->button == Mouse::Button::Left) {
                const Vec2 point{static_cast<float>(button->position.x),
                                 static_cast<float>(button->position.y)};
                if (!impl_->popupWidget_->hitTest(point)) {
                    closePopup();
                    return true;
                }
            }
            impl_->popupWidget_->processEvent(event);
            return true;
        }
    }

    if (const auto* button = event.getIf<Event::MouseButtonPressed>();
        button && button->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(button->position.x),
                         static_cast<float>(button->position.y)};
        UIWidget* hit = widgetAt(point);
        setFocus(hit && hit->acceptsFocus() ? hit : nullptr);
    }

    if (event.is<Event::TextEntered>() || event.is<Event::KeyPressed>() ||
        event.is<Event::KeyReleased>()) {
        if (impl_->focusedWidget_ && impl_->focusedWidget_->isVisible()) {
            return impl_->focusedWidget_->processEvent(event);
        }
        return false;
    }

    for (int i = static_cast<int>(impl_->rootWidgets_.size()) - 1; i >= 0;
         --i) {
        UIWidget* widget = impl_->rootWidgets_[i].get();
        if (widget && widget->processEvent(event)) {
            return true;
        }
    }
    return false;
}

void UIManager::setFocus(UIWidget* widget) {
    if (impl_->focusedWidget_ == widget) {
        return;
    }
    UIWidget* old = impl_->focusedWidget_;
    impl_->focusedWidget_ = widget;
    if (old) {
        old->handleFocusLost();
    }
    if (widget) {
        widget->handleFocusGained();
    }
    if (impl_->focusChangedCb_) {
        impl_->focusChangedCb_(widget);
    }
}

UIWidget* UIManager::focusedWidget() const noexcept {
    return impl_->focusedWidget_;
}

void UIManager::setFocusChangedCallback(FocusChangedCallback cb) {
    impl_->focusChangedCb_ = std::move(cb);
}

void UIManager::setPopup(std::shared_ptr<UIWidget> popup) {
    if (!popup) {
        closePopup();
        return;
    }
    if (impl_->popupWidget_ && impl_->popupWidget_ != popup.get()) {
        closePopup();
    }
    popup->setZOrder(std::numeric_limits<int>::max());
    UIWidget* raw = popup.get();
    const bool already_root =
        std::any_of(impl_->rootWidgets_.begin(), impl_->rootWidgets_.end(),
                    [raw](const std::shared_ptr<UIWidget>& root) {
                        return root.get() == raw;
                    });
    if (!already_root) {
        addWidget(std::move(popup));
    }
    impl_->popupWidget_ = raw;
}

void UIManager::closePopup() {
    if (!impl_->popupWidget_) {
        return;
    }
    UIWidget* popup = impl_->popupWidget_;
    impl_->popupWidget_ = nullptr;
    if (impl_->focusedWidget_ == popup) {
        setFocus(nullptr);
    }
    impl_->activeWidget_.reset();
    removeWidget(*popup);
}

UIWidget* UIManager::popupWidget() const noexcept {
    return impl_->popupWidget_;
}

void UIManager::setActiveWidget(std::shared_ptr<UIWidget> widget) const {
    impl_->activeWidget_ = std::move(widget);
}

UIWidget* UIManager::activeWidget() const noexcept {
    return impl_->activeWidget_.lock().get();
}

void UIManager::draw(RenderTarget& target, RenderStates states) const {
    impl_->sortRoots();

    const Vec2 target_size = target.size();
    if (impl_->cachedParentSize_.x != target_size.x ||
        impl_->cachedParentSize_.y != target_size.y) {
        impl_->cachedParentSize_ = target_size;
        applyLayout(impl_->cachedParentSize_);
    }

    for (auto& root : impl_->rootWidgets_) {
        if (root->isVisible()) {
            root->draw(target, states);
        }
    }
}

UIWidget* UIManager::widgetAt(Vec2 point) {
    return const_cast<UIWidget*>(std::as_const(*this).widgetAt(point));
}

const UIWidget* UIManager::widgetAt(Vec2 point) const {
    impl_->sortRoots();
    for (auto it = impl_->rootWidgets_.rbegin();
         it != impl_->rootWidgets_.rend(); ++it) {
        if (UIWidget* found = it->get()->hitTest(point)) {
            return found;
        }
    }
    return nullptr;
}

void UIManager::addWidget(std::shared_ptr<UIWidget> widget) {
    impl_->injectStyleRecursive(*widget);
    widget->setManager(this);
    impl_->rootWidgets_.push_back(std::move(widget));
    impl_->rootsMutated_ = true;
}

void UIManager::applyWidgetStyle(UIWidget& widget) const {
    impl_->injectStyleRecursive(widget);
}

void UIManager::setResourceRegistry(UiResourceRegistry* registry) noexcept {
    impl_->resource_registry = registry;
}

UiResourceRegistry* UIManager::resourceRegistry() const noexcept {
    return impl_->resource_registry;
}

void UIManager::setTextRenderer(UiText* text) noexcept {
    impl_->text_renderer = text;
}

UiText* UIManager::textRenderer() const noexcept {
    return impl_->text_renderer;
}

void UIManager::applyLayout(Vec2 parent_size) const {
    for (auto& root : impl_->rootWidgets_) {
        const UIDock& dock = root->dockLayout();
        if (dock.isDocked()) {
            root->setPosition(dock.resolve(root->size(), parent_size));
        }
    }
}

void UIManager::refreshLayout() const {
    if (impl_->cachedParentSize_.x > 0.0f) {
        applyLayout(impl_->cachedParentSize_);
    }
}

Vec2 UIManager::uiSize() const noexcept {
    return impl_->cachedParentSize_;
}

}  // namespace loom::ui
