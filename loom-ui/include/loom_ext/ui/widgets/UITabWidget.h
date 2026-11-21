#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/layout/UILayout.h>

#include <memory>
#include <vector>

namespace loom::ui {

enum class TabPosition : std::uint8_t { Top, Left };

class LOOM_UI_API UITabWidget : public UILayout {
public:
    UITabWidget();
    ~UITabWidget() override;

    void addTab(const String& label, std::shared_ptr<UIWidget> page);
    void setTabText(int index, const String& label);
    int tabCount() const noexcept;

    void setSelectedIndex(int index);
    int selectedIndex() const noexcept;
    const String& selectedTabLabel() const noexcept;

    Signal<int>& onTabChanged() noexcept;

    void setTabPosition(TabPosition position);
    TabPosition tabPosition() const noexcept;

    Vec2 naturalSize() const override;
    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;

protected:
    void doRelayout() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
