#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/style/WidgetOutline.h>

namespace loom::ui {

class LOOM_UI_API UILineEditStyle : public UIWidgetStyle {
public:
    UILineEditStyle();

    WidgetType styleType() const final { return WidgetType::LineEdit; }
    static WidgetType staticType() { return WidgetType::LineEdit; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UILineEditStyle> makeDefault();

    WidgetOutlineStates outlines{
        {Color{90, 90, 100}, 1.5f},
        {colors::kOutlineHover, 1.5f},
        {Color{200, 220, 255}, 1.5f},
        {colors::kOutlineDisabled, 1.5f},
    };
    Color focusRing{colors::kLineEditFocusRing};
    Background focusFill{colors::kLineEditFocusFill};
    Color focusText{colors::kWhite};
    Color caretColor{colors::kLineEditCaret};
    float caretWidth = sizes::kLineEditCaret;
    float caretBlinkInterval = 0.5f;
    Color placeholderColor{colors::kLineEditPlaceholder};
    unsigned fontSize = sizes::kFontSize;
    float paddingX = sizes::kLineEditPadX;
    float paddingY = sizes::kLineEditPadY;
    float cornerRadius = sizes::kCornerRadius;
};

}  // namespace loom::ui
