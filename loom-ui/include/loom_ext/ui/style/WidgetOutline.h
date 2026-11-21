#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/style/UIColors.h>


namespace loom::ui
{

/// Bundled stroke + corner radius for widget styles.
///
/// HC-04: the default carries a colour preset (kOutline) with zero
/// thickness on purpose -- an outline is opt-in (the base style's
/// std::optional stays disengaged until a theme or widget assigns
/// WidgetOutline{}), so the colour is pre-staged for the moment a stroke
/// is switched on; thickness = 0 keeps the bundle itself stroke-off.
struct WidgetOutline
{
    Color color{colors::kOutline};
    float thickness = 0.f;
    float cornerRadius = 0.f;
};

/// Per-state outline bundle shared by the button-family styles (Button,
/// CheckBox, RadioButton) and UILineEditStyle -- the four interaction-state
/// strokes that previously lived as four duplicated WidgetOutline members.
/// Order matches UIWidget::State (Normal/Hover/Pressed/Disabled).
struct WidgetOutlineStates
{
    WidgetOutline normal;
    WidgetOutline hover;
    WidgetOutline pressed;
    WidgetOutline disabled;

    /// Outline bundle for the widget's interaction state. @p state uses
    /// the UIWidget::State index order (0=Normal .. 3=Disabled); callers
    /// pass `static_cast<int>(widget.currentState())`. Kept index-based so
    /// this header keeps no dependency on UIWidget::State. The non-const
    /// overload serves the serializer's write path (mutable targets).
    WidgetOutline& forState(int state)
    {
        switch (state)
        {
        case 1:  return hover;
        case 2:  return pressed;
        case 3:  return disabled;
        default: return normal;
        }
    }

    const WidgetOutline& forState(int state) const
    {
        switch (state)
        {
        case 1:  return hover;
        case 2:  return pressed;
        case 3:  return disabled;
        default: return normal;
        }
    }
};

} // namespace loom::ui
