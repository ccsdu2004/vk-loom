#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>
#include <optional>

namespace loom::ui {

class UISliderStyle;

class LOOM_UI_API UISlider : public UIWidget {
public:
    enum class Orientation { Horizontal, Vertical };

    UISlider();
    ~UISlider() override;

    void setRange(float min, float max);
    float getMinValue() const noexcept;
    float getMaxValue() const noexcept;

    void setValue(float value);
    float getValue() const noexcept;

    void setStep(float step);
    float getStep() const noexcept;

    void setPercent(float percent);
    float getPercent() const noexcept;

    void setOrientation(Orientation orientation);
    Orientation getOrientation() const noexcept;

    void setTrackColor(Color color);
    void setThumbColor(Color color);
    void setThumbHoverColor(Color color);
    void setThumbPressedColor(Color color);
    void setThumbSize(float width, float height);
    void setCornerRadius(float radius);
    void setTrackThickness(float thickness);

    Signal<float>& onValueChanged() noexcept;

    bool processEvent(const Event& event) override;
    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

protected:
    explicit UISlider(WidgetType type);
    void setSliderStyle(const UISliderStyle& style);

    virtual float thumbLength() const;
    virtual void onTrackClicked(const Vec2& mouse_position, const Rect& content);

    const UISliderStyle& sliderStyle() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
