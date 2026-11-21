#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UISliderStyle.h>

namespace loom::ui {

class LOOM_UI_API UIScrollBarStyle : public UISliderStyle {
public:
    UIScrollBarStyle();

    static WidgetType staticType() { return WidgetType::ScrollBar; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UIScrollBarStyle> makeDefault();
};

}  // namespace loom::ui
