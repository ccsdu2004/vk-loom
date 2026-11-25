#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/widgets/UISlider.h>

#include <memory>

namespace loom::ui {

class LOOM_UI_API UIScrollBar : public UISlider {
public:
    UIScrollBar();
    ~UIScrollBar() override;

    void setScrollArea(float contentSize, float viewportSize);
    float contentSize() const noexcept;
    float viewportSize() const noexcept;

    void pageUp();
    void pageDown();

protected:
    float thumbLength() const override;
    void onTrackClicked(const Vec2& mouse_position, const Rect& content) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
