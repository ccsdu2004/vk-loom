#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>

namespace loom::ui {

class LOOM_UI_API UILineStyle : public UIWidgetStyle {
public:
    UILineStyle();

    WidgetType styleType() const final { return WidgetType::Line; }
    static WidgetType staticType() { return WidgetType::Line; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UILineStyle> makeDefault();

    Color lineColor{255, 255, 255, 100};
    float lineThickness = 1.0f;
    float lengthRatio = 0.7f;
};

}  // namespace loom::ui
