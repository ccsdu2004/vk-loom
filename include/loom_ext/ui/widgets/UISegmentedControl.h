#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>
#include <vector>

namespace loom::ui {

class LOOM_UI_API UISegmentedControl : public UIWidget {
public:
    UISegmentedControl();
    ~UISegmentedControl() override;

    void addSegment(String label);
    void clearSegments();
    std::size_t segmentCount() const noexcept;

    void setSelectedIndex(int index);
    int selectedIndex() const noexcept;

    Signal<int>& onSelectionChanged() noexcept;

    bool processEvent(const Event& event) override;
    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
