#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>

namespace loom::ui {

class LOOM_UI_API UISliderStyle : public UIWidgetStyle {
public:
    explicit UISliderStyle(WidgetType type = WidgetType::Slider);

    WidgetType styleType() const final { return widgetType(); }
    static WidgetType staticType() { return WidgetType::Slider; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UISliderStyle> makeDefault();

    Background trackFill{colors::kSliderTrack};
    Background normalThumb{colors::kSliderThumb};
    Background hoverThumb{colors::kSliderThumbHover};
    Background pressedThumb{colors::kSliderThumbPressed};

    float thumbWidth = sizes::kSliderThumb;
    float thumbHeight = sizes::kSliderThumb;
    float trackThickness = sizes::kSliderTrack;
};

}  // namespace loom::ui
