#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/layout/UILayout.h>

#include <memory>

namespace loom::ui {

/// Draggable panel with a title bar and a single content widget. The content
/// is sized to the panel's content rect; auto-fit mode instead grows the
/// panel from the content's natural size.
class LOOM_UI_API UIPanel : public UILayout {
public:
    UIPanel();
    ~UIPanel() override;

    LOOM_UI_NONCOPYABLE(UIPanel);
    UIPanel(UIPanel&&) = delete;
    UIPanel& operator=(UIPanel&&) = delete;

    // -- Title -------------------------------------------------
    void setTitle(const String& title);
    const String& title() const noexcept;

    // -- Content -----------------------------------------------
    void setContent(std::shared_ptr<UIWidget> content);
    UIWidget* content() const noexcept;

    // -- Auto-fit ----------------------------------------------
    void setAutoFitContent(bool fit);
    bool autoFitContent() const noexcept;
    void fitToContent();

    // -- Drag ---------------------------------------------------
    void setDraggable(bool draggable);
    bool isDraggable() const noexcept;
    void setDragClampRect(Rect rect);
    void clearDragClampRect();

    // -- Style helpers -----------------------------------------
    void setTitleBarHeight(float height);
    float titleBarHeight() const noexcept;
    void setTitleFontSize(unsigned size);
    unsigned titleFontSize() const noexcept;
    void setContentInset(float inset);
    float contentInset() const noexcept;
    void setTitleAlignment(HAnchor align);
    HAnchor titleAlignment() const noexcept;

    // -- UIWidget / UILayout overrides -------------------------
    void setVisible(bool visible) override;
    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    void onChildResized() override;
    void onThemeUpdated() override;
    void doRelayout() override;

    void toggle();

protected:
    void relayoutContent();
    void applyThemeStyle();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
