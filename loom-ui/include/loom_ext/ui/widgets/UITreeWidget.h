#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIScrollableContainer.h>

#include <memory>

namespace loom::ui {

/// Hierarchical tree with expand/collapse arrows, single selection and an
/// internal scroll bar. Visible rows are drawn and hit-tested directly.
class LOOM_UI_API UITreeWidget : public UIScrollableContainer {
public:
    struct Node;

    UITreeWidget();
    ~UITreeWidget() override;

    Node* addNode(Node* parent, const String& text);
    void removeNode(Node* node);
    void clear();

    Node* root() const;
    const String& nodeText(Node* node) const;
    std::size_t childCount(Node* node) const;
    Node* parentOf(Node* node) const;

    void setExpanded(Node* node, bool expanded);
    bool isExpanded(Node* node) const;
    void expandAll();
    void collapseAll();

    void setSelected(Node* node);
    Node* selectedNode() const;

    Signal<Node*, bool>& onNodeExpanded() noexcept;
    Signal<Node*>& onNodeSelected() noexcept;

    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

protected:
    void doRelayout() override;

private:
    void rebuild();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
