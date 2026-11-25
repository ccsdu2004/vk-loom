#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>

namespace loom::ui {

class LOOM_UI_API UIProgressBarStyle : public UIWidgetStyle {
public:
    UIProgressBarStyle();

    WidgetType styleType() const final { return WidgetType::ProgressBar; }
    static WidgetType staticType() { return WidgetType::ProgressBar; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UIProgressBarStyle> makeDefault();

    Background trackColor{colors::kFillMuted};
    Background fillColor{colors::kProgressFill};
    Color borderColor{colors::kOutline};
    std::optional<Color> textColor;
    float marqueePeriod = sizes::kMarqueePeriod;
};

}  // namespace loom::ui
