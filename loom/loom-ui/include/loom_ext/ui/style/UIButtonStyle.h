#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/style/WidgetOutline.h>

namespace loom::ui {

/// Style for text/image buttons: per-state text colour, outline and hover
/// animation inherited from UIWidgetStyle.
class LOOM_UI_API UIButtonStyle : public UIWidgetStyle {
public:
    explicit UIButtonStyle(WidgetType type);

    WidgetType styleType() const final;
    static WidgetType staticType() { return WidgetType::Button; }
    std::unique_ptr<UIWidgetStyle> clone() const override;
    static std::unique_ptr<UIButtonStyle> makeDefault(WidgetType type);

    WidgetOutlineStates outlines{
        {colors::kOutline, 1.0f},
        {colors::kOutlineHover, 1.0f},
        {colors::kWhite, 2.0f},
        {colors::kOutlineDisabled, 1.0f},
    };

private:
    WidgetType type_;
};

}  // namespace loom::ui
