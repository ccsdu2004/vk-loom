#include <loom_ext/ui/widgets/UITreeWidget.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIScrollBar.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UITreeWidget::Node {
    String text;
    Node* parent = nullptr;
    std::vector<std::unique_ptr<Node>> children;
    bool expanded = true;
};

struct UITreeWidget::Impl {
    std::unique_ptr<Node> root = std::make_unique<Node>();
    Node* selected = nullptr;
    std::shared_ptr<UIWidget> spacer;
    std::vector<Node*> visible;
    std::vector<int> depths;
    bool dirty = true;
    float row_height = 22.0f;
    Signal<Node*, bool> expanded_changed;
    Signal<Node*> selection_changed;

    void markDirty() { dirty = true; }
};

UITreeWidget::UITreeWidget()
    : UIScrollableContainer(WidgetType::Tree),
      impl_(std::make_unique<Impl>()) {
    setSize({240.0f, 240.0f});
    setScrollStep(22.0f);
    impl_->spacer = std::make_shared<UIWidget>();
    impl_->spacer->setDrawBackground(false);
    setContent(impl_->spacer);
}

UITreeWidget::~UITreeWidget() = default;

UITreeWidget::Node* UITreeWidget::addNode(Node* parent, const String& text) {
    Node* owner = parent != nullptr ? parent : impl_->root.get();
    auto node = std::make_unique<Node>();
    node->text = text;
    node->parent = owner;
    Node* raw = node.get();
    owner->children.push_back(std::move(node));
    impl_->markDirty();
    return raw;
}

namespace {
bool containsNode(const UITreeWidget::Node* root,
                  const UITreeWidget::Node* candidate) {
    if (root == nullptr || candidate == nullptr) {
        return false;
    }
    if (root == candidate) {
        return true;
    }
    for (const auto& child : root->children) {
        if (containsNode(child.get(), candidate)) {
            return true;
        }
    }
    return false;
}
}  // namespace
void UITreeWidget::removeNode(Node* node) {
    if (node == nullptr || node == impl_->root.get()) {
        return;
    }
    Node* parent = node->parent;
    if (parent == nullptr) {
        return;
    }
    if (impl_->selected != nullptr &&
        containsNode(node, impl_->selected)) {
        impl_->selected = nullptr;
        impl_->selection_changed.emit(nullptr);
    }
    auto it = std::find_if(
        parent->children.begin(), parent->children.end(),
        [node](const std::unique_ptr<Node>& child) { return child.get() == node; });
    if (it != parent->children.end()) {
        parent->children.erase(it);
        impl_->markDirty();
    }
}

void UITreeWidget::clear() {
    impl_->root->children.clear();
    impl_->selected = nullptr;
    impl_->markDirty();
}

UITreeWidget::Node* UITreeWidget::root() const { return impl_->root.get(); }

const String& UITreeWidget::nodeText(Node* node) const {
    static const String empty;
    return node != nullptr ? node->text : empty;
}

std::size_t UITreeWidget::childCount(Node* node) const {
    return node != nullptr ? node->children.size() : 0u;
}

UITreeWidget::Node* UITreeWidget::parentOf(Node* node) const {
    return node != nullptr ? node->parent : nullptr;
}

void UITreeWidget::setExpanded(Node* node, bool expanded) {
    if (node == nullptr || node->expanded == expanded) {
        return;
    }
    node->expanded = expanded;
    impl_->markDirty();
    impl_->expanded_changed.emit(node, expanded);
}

bool UITreeWidget::isExpanded(Node* node) const {
    return node != nullptr && node->expanded;
}

void UITreeWidget::expandAll() {
    const auto walk = [](auto&& self, Node* node) -> void {
        node->expanded = true;
        for (auto& child : node->children) {
            self(self, child.get());
        }
    };
    walk(walk, impl_->root.get());
    impl_->markDirty();
}

void UITreeWidget::collapseAll() {
    const auto walk = [](auto&& self, Node* node) -> void {
        node->expanded = false;
        for (auto& child : node->children) {
            self(self, child.get());
        }
    };
    walk(walk, impl_->root.get());
    impl_->markDirty();
}

void UITreeWidget::setSelected(Node* node) {
    if (node != nullptr && !containsNode(impl_->root.get(), node)) {
        return;
    }
    if (impl_->selected == node) {
        return;
    }
    impl_->selected = node;
    impl_->selection_changed.emit(node);
}

UITreeWidget::Node* UITreeWidget::selectedNode() const {
    return impl_->selected;
}

Signal<UITreeWidget::Node*, bool>& UITreeWidget::onNodeExpanded() noexcept {
    return impl_->expanded_changed;
}

Signal<UITreeWidget::Node*>& UITreeWidget::onNodeSelected() noexcept {
    return impl_->selection_changed;
}

void UITreeWidget::rebuild() {
    impl_->visible.clear();
    impl_->depths.clear();
    const auto walk = [&](auto&& self, Node* node, int depth) -> void {
        for (auto& child : node->children) {
            impl_->visible.push_back(child.get());
            impl_->depths.push_back(depth);
            if (child->expanded) {
                self(self, child.get(), depth + 1);
            }
        }
    };
    walk(walk, impl_->root.get(), 0);
    if (impl_->spacer) {
        impl_->spacer->setSize(
            {std::max(1.0f, size().x - sizes::kScrollbarWidth),
             std::max(1.0f, static_cast<float>(impl_->visible.size()) *
                                impl_->row_height)});
    }
    impl_->dirty = false;
}

void UITreeWidget::doRelayout() {
    UIScrollableContainer::doRelayout();
    if (auto* bar = scrollBar()) {
        bar->setPosition({size().x - sizes::kScrollbarWidth, 0.0f});
        bar->setSize({sizes::kScrollbarWidth, size().y});
        bar->setScrollArea(static_cast<float>(impl_->visible.size()) *
                               impl_->row_height,
                           size().y);
        bar->setValue(scrollOffset());
    }
}

void UITreeWidget::update(float dt) {
    if (impl_->dirty) {
        rebuild();
    }
    UIScrollableContainer::update(dt);
}

bool UITreeWidget::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    if (const auto* wheel = event.getIf<Event::MouseWheelScrolled>()) {
        const Vec2 point{static_cast<float>(wheel->position.x),
                         static_cast<float>(wheel->position.y)};
        if (contains(point)) {
            setScrollOffset(scrollOffset() - wheel->delta * scrollStep());
            return true;
        }
    }
    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        const Rect bounds{position(), size()};
        if (!bounds.contains(point)) {
            return false;
        }
        const float local_y = point.y - bounds.position.y + scrollOffset();
        const int row = static_cast<int>(local_y / impl_->row_height);
        if (row < 0 || row >= static_cast<int>(impl_->visible.size())) {
            return false;
        }
        Node* node = impl_->visible[static_cast<std::size_t>(row)];
        if (point.x >=
            bounds.right() - sizes::kScrollbarWidth) {
            return UIScrollableContainer::processEvent(event);
        }
        if (!node->children.empty()) {
            setExpanded(node, !node->expanded);
        }
        setSelected(node);
        return true;
    }
    return UIScrollableContainer::processEvent(event);
}

Vec2 UITreeWidget::naturalSize() const { return {240.0f, 240.0f}; }

void UITreeWidget::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const Rect bounds{position(), size()};
    const UIWidgetStyle* widget_style = effectiveStyle();
    const bool textured =
        widget_style != nullptr && widget_style->normal.isTexture();
    if (textured) {
        widget_style->normal.draw(target, bounds, states);
    } else {
        target.fillRect(bounds, Color{28, 30, 38, 255});
    }

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    const float offset = std::clamp(
        scrollOffset(), 0.0f,
        std::max(0.0f, static_cast<float>(impl_->visible.size()) *
                              impl_->row_height - bounds.size.y));

    target.pushClip(bounds);
    for (std::size_t i = 0; i < impl_->visible.size(); ++i) {
        const float y = bounds.position.y +
                        static_cast<float>(i) * impl_->row_height - offset;
        if (y + impl_->row_height < bounds.position.y ||
            y > bounds.bottom()) {
            continue;
        }
        Node* node = impl_->visible[i];
        const float indent =
            8.0f + static_cast<float>(impl_->depths[i]) * 16.0f;
        if (node == impl_->selected) {
            const Rect row{{bounds.position.x, y},
                           {bounds.size.x - sizes::kScrollbarWidth,
                            impl_->row_height}};
            if (widget_style != nullptr &&
                widget_style->pressed.isTexture()) {
                widget_style->pressed.draw(target, row, states);
            } else {
                target.fillRect(row, Color{60, 90, 150, 220});
            }
        }
        if (!node->children.empty()) {
            const float cx = bounds.position.x + indent;
            const float cy = y + impl_->row_height * 0.5f;
            if (node->expanded) {
                target.fillRect({{cx - 4.0f, cy - 1.0f}, {8.0f, 2.0f}},
                                Color{180, 190, 210, 255});
                target.fillRect({{cx - 1.0f, cy - 4.0f}, {2.0f, 8.0f}},
                                Color{180, 190, 210, 255});
            } else {
                target.fillRect({{cx - 4.0f, cy - 1.0f}, {8.0f, 2.0f}},
                                Color{180, 190, 210, 255});
            }
        }
        if (text != nullptr && text->valid() && !node->text.empty()) {
            TextRunStyle style;
            style.size = 13;
            style.color = textured ? Color{26, 36, 56, 255}
                                   : Color{214, 220, 232, 255};
            const TextMetrics metrics = text->measure(node->text, style);
            TextDrawCommand command;
            command.text = node->text;
            command.rect = {{bounds.position.x + indent + 8.0f,
                             y + (impl_->row_height - metrics.height) * 0.5f},
                            {metrics.width, metrics.height}};
            command.style = style;
            text->draw(target, command);
        }
    }
    target.popClip();

    if (auto* bar = scrollBar()) {
        bar->draw(target, states);
    }
}

}  // namespace loom::ui
