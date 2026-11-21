#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/style/WidgetOutline.h>

namespace loom::ui {

class LOOM_UI_API UICheckBoxStyle : public UIWidgetStyle {
public:
    UICheckBoxStyle();

    WidgetType styleType() const final { return WidgetType::CheckBox; }
    static WidgetType staticType() { return WidgetType::CheckBox; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UICheckBoxStyle> makeDefault();

    WidgetOutlineStates outlines{
        {colors::kOutline, 2.0f},
        {colors::kOutlineHover, 2.0f},
        {colors::kWhite, 2.0f},
        {colors::kOutlineDisabled, 2.0f},
    };
    Color checkedRing{colors::kAccent};
    Background checkedFill{colors::kAccent};
    Color checkedMark{colors::kWhite};
    float indicatorSize = sizes::kIndicatorSize;
    float indicatorGap = sizes::kIndicatorGap;
    float cornerRadius = 3.0f;
    float checkThickness = 2.0f;
    unsigned fontSize = sizes::kFontSize;
};

}  // namespace loom::ui
