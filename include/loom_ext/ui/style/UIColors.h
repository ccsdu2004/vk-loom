#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>


/// Named colour constants for the built-in widget-style defaults.
///
/// Every default colour that appears in more than one place (a style
/// member initializer plus its serializer field-table mirror, or shared
/// across several styles) lives here exactly once. Single-use literals
/// stay inline at their call site.
///
/// Names describe the role, not the value: roles that happen to share a
/// value keep separate constants so retuning one cannot silently change
/// the other. Constants are `inline constexpr` (SFML 3.1 Color is
/// constexpr-constructible) -- no export macro needed.
namespace loom::ui::colors
{

// -- Generic ------------------------------------------------------

inline constexpr Color kTransparent{0, 0, 0, 0};
inline constexpr Color kWhite{255, 255, 255, 255};

// -- Base widget fills (UIWidgetStyle per-state Backgrounds) -------

inline constexpr Color kWidgetNormal{60, 60, 60, 255};
inline constexpr Color kWidgetHover{80, 140, 220, 255};
inline constexpr Color kWidgetPressed{40, 40, 40, 255};
/// Disabled fill sits well BELOW the theme's panel body (~35) and the
/// normal button fill (60) so a disabled button reads as a recessed,
/// near-invisible well -- the dark backdrop is what lifts the kTextDisabled
/// text (80) and the disabled outline (100) out of the panel background.
inline constexpr Color kWidgetDisabled{20, 20, 24, 255};

// -- Select-control indicator fills (CheckBox / RadioButton) -------
// The disabled state reuses kWidgetDisabled.

inline constexpr Color kIndicatorNormal{45, 45, 55, 255};
inline constexpr Color kIndicatorHover{60, 60, 75, 255};
inline constexpr Color kIndicatorPressed{35, 35, 45, 255};

// -- Shared region fills --------------------------------------------

/// Muted fill -- WidgetStateStyle default, ProgressBar track.
inline constexpr Color kFillMuted{60, 60, 60, 200};
/// Zebra striping shared by Table and Tree rows.
inline constexpr Color kRowOdd{58, 58, 68, 255};
inline constexpr Color kRowEven{70, 70, 82, 255};

// -- Accent (checked / selected highlight) --------------------------

inline constexpr Color kAccent{70, 120, 200, 255};

// -- Text -------------------------------------------------------------

inline constexpr Color kText{220, 220, 220, 255};
inline constexpr Color kTextPressed{180, 180, 180, 255};
inline constexpr Color kTextDisabled{80, 80, 80, 255};
/// Dimmed labels, arrows and secondary text.
inline constexpr Color kTextSecondary{200, 200, 200, 255};

// -- Outlines / borders -------------------------------------------------

inline constexpr Color kOutline{180, 180, 180, 255};
inline constexpr Color kOutlineHover{140, 200, 255, 255};
inline constexpr Color kOutlineDisabled{100, 100, 100, 150};
/// Outer border shared by Panel and Table.
inline constexpr Color kBorder{100, 100, 120, 200};

// -- Internal scroll bars -------------------------------------------------

inline constexpr Color kScrollbarTrack{60, 66, 88, 255};
inline constexpr Color kScrollbarThumb{130, 140, 170, 255};

// -- Slider ------------------------------------------------------------------

inline constexpr Color kSliderTrack{80, 80, 80, 200};
inline constexpr Color kSliderThumb{220, 220, 220, 255};
inline constexpr Color kSliderThumbHover{240, 240, 240, 255};
inline constexpr Color kSliderThumbPressed{200, 200, 200, 255};

// -- ProgressBar ---------------------------------------------------------------

/// Bar fill -- same neutral gray as kOutline, independent role.
inline constexpr Color kProgressFill{180, 180, 180, 255};

// -- Panel --------------------------------------------------------------------

inline constexpr Color kPanelTitle{50, 50, 60, 230};
inline constexpr Color kPanelBody{35, 35, 45, 230};

// -- Tab widget ------------------------------------------------------------------

inline constexpr Color kTabFill{50, 50, 62, 230};
inline constexpr Color kTabText{180, 180, 190, 255};
inline constexpr Color kTabSelected{70, 120, 200, 230};
inline constexpr Color kTabHover{72, 72, 92, 230};

// -- Toast ------------------------------------------------------------------------

inline constexpr Color kToastInfo{45, 45, 60, 235};
inline constexpr Color kToastInfoText{220, 220, 230, 255};
inline constexpr Color kToastSuccess{35, 70, 45, 235};
inline constexpr Color kToastSuccessText{200, 235, 210, 255};
inline constexpr Color kToastWarning{80, 62, 28, 235};
inline constexpr Color kToastWarningText{240, 225, 190, 255};
inline constexpr Color kToastError{80, 38, 38, 235};
inline constexpr Color kToastErrorText{240, 200, 200, 255};
inline constexpr Color kToastBorder{120, 120, 140, 160};

// -- LineEdit ------------------------------------------------------------------------

inline constexpr Color kLineEditFocusRing{100, 170, 255, 255};
inline constexpr Color kLineEditFocusFill{35, 40, 50, 255};
inline constexpr Color kLineEditCaret{230, 230, 240, 255};
inline constexpr Color kLineEditPlaceholder{120, 120, 130, 255};

// -- Segmented control (gradient endpoints) ----------------------------------------------

inline constexpr Color kSegmentStart{45, 45, 55, 230};
inline constexpr Color kSegmentEnd{60, 60, 80, 230};

// -- Table -------------------------------------------------------------------------------

inline constexpr Color kTableGrid{70, 70, 80, 150};

// -- Tree ---------------------------------------------------------------------------------

inline constexpr Color kTreeArrow{150, 150, 150, 255};

// -- LineEdit per-state outline (widget-file literals promoted here; the
//    pressed ring is a brighter focus-tinted variant of kOutlineHover) ------

inline constexpr Color kLineEditOutline{90, 90, 100, 255};
inline constexpr Color kLineEditOutlinePressed{200, 220, 255, 255};

// -- Context menu chrome (dark floating menu over the map) ---------------------

inline constexpr Color kContextMenuBody{30, 34, 46, 240};
inline constexpr Color kContextMenuTitle{18, 21, 30, 240};
inline constexpr Color kContextMenuBorder{120, 130, 150, 220};
inline constexpr Color kContextMenuText{235, 235, 235, 255};

} // namespace loom::ui::colors
