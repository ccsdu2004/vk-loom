#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/layout/UIDock.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>

namespace loom::ui {

class LOOM_UI_API UIPanelStyle : public UIWidgetStyle {
public:
    UIPanelStyle();

    WidgetType styleType() const override { return WidgetType::Panel; }
    static WidgetType staticType() { return WidgetType::Panel; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UIPanelStyle> makeDefault();

    float titleBarHeight = sizes::kPanelTitleBar;
    Background titleBarColor{colors::kPanelTitle};
    Color titleTextColor{colors::kText};
    unsigned titleFontSize = sizes::kFontSize;
    HAnchor titleAlignment = HAnchor::Left;

    Background bodyColor{colors::kPanelBody};
    Color borderColor{colors::kBorder};
    float borderThickness = sizes::kBorderThin;
    float contentInset = sizes::kPanelInset;
    Color bodyTextColor{200, 200, 200, 255};
    unsigned bodyFontSize = 18;
};

}  // namespace loom::ui
