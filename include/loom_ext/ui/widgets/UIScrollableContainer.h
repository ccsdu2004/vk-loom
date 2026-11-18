#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/layout/UILayout.h>

#include <memory>

namespace loom::ui {

class UIScrollBar;

/// Vertical scroll container with one content widget and an internal
/// scroll bar. Content is clipped to the container bounds; wheel input
/// updates the scroll offset. Widgets that need virtualized rows can build
/// on top of this by replacing the content widget.
class LOOM_UI_API UIScrollableContainer : public UILayout {
public:
    UIScrollableContainer();
    ~UIScrollableContainer() override;

    LOOM_UI_NONCOPYABLE(UIScrollableContainer);
    UIScrollableContainer(UIScrollableContainer&&) = delete;
    UIScrollableContainer& operator=(UIScrollableContainer&&) = delete;

    void setContent(std::shared_ptr<UIWidget> content);
    UIWidget* content() const noexcept;

    void setScrollStep(float step);
    float scrollStep() const noexcept;

    void setScrollOffset(float offset);
    float scrollOffset() const noexcept;

    UIScrollBar* scrollBar() const noexcept;

    bool processEvent(const Event& event) override;
    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    void doRelayout() override;
    void onChildResized() override;

protected:
    explicit UIScrollableContainer(WidgetType type);
    void createScrollBar();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
