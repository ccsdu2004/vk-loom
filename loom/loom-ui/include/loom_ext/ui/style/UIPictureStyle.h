#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>

namespace loom::ui {

/// Style for UIPicture -- per-state sprite tints.
class LOOM_UI_API UIPictureStyle : public UIWidgetStyle {
public:
    UIPictureStyle();

    WidgetType styleType() const final { return WidgetType::Picture; }
    static WidgetType staticType() { return WidgetType::Picture; }
    std::unique_ptr<UIWidgetStyle> clone() const override;

    static std::unique_ptr<UIPictureStyle> makeDefault();

    Color normalTint{colors::kWhite};
    Color selectedTint{255, 215, 0, 255};
    Color disabledTint{128, 128, 128, 128};
};

}  // namespace loom::ui
