#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/widgets/UIPanel.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::ui {

/// Right-click style context menu built from a UIPanel plus text buttons.
class LOOM_UI_API UIContextMenu : public UIPanel {
public:
    UIContextMenu();
    ~UIContextMenu() override;

    void addItem(const std::string& label, std::function<void()> on_click);
    void clearItems();
    bool empty() const noexcept;

    void showAt(float x, float y);
    void hide();

    void setItemHeight(float height);
    float itemHeight() const noexcept;
    void setMenuWidth(float width);
    float menuWidth() const noexcept;

    void update(float dt) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
