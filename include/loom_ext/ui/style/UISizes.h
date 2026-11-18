#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <cstddef>

/// Named geometry/size constants for the built-in widget-style defaults.
///
/// Same convention as UIColors.h: a default size that appears in more
/// than one place (a style member initializer plus its serializer
/// field-table mirror, or shared across several styles) lives here
/// exactly once. Single-use literals stay inline at their call site.
///
/// Names describe the role, not the value: roles that happen to share a
/// value keep separate constants so retuning one cannot silently change
/// the other.
namespace loom::ui::sizes
{

// -- Indicator geometry (CheckBox / RadioButton) ---------------------

inline constexpr float kIndicatorSize = 16.f;
inline constexpr float kIndicatorGap = 8.f;

// -- Typography -------------------------------------------------------

inline constexpr unsigned kFontSize = 14u;

// -- Internal scroll bars ----------------------------------------------

inline constexpr float kScrollbarWidth = 8.f;
/// Wheel scroll step for list-like containers (List / Tree).
inline constexpr float kScrollStep = 30.f;
/// Table scrolls in finer increments (denser rows).
inline constexpr float kTableScrollStep = 20.f;
/// Minimum scroll-bar thumb length -- keeps an almost-full track grabbable.
inline constexpr float kScrollbarMinThumb = 20.f;
/// Cross-axis length of the internal scroll-bar thumbs (fixed axis; the
/// scroll-axis length comes from the content/viewport ratio).
inline constexpr float kScrollbarThumbBreadth = 20.f;
/// Scroll-bar auto-fade: idle seconds before dimming, dimmed opacity and
/// the fade transition time (UIScrollChrome).
inline constexpr float kScrollbarFadeIdle = 1.5f;
inline constexpr float kScrollbarFadeAlpha = 0.35f;
inline constexpr float kScrollbarFadeDuration = 0.3f;

// -- Shared padding / radii / spacing -------------------------------------

/// Symmetric text padding inside list item buttons.
inline constexpr float kItemPadX = 8.f;
/// Border / outline thickness used by several widgets.
inline constexpr float kBorderThin = 1.f;
/// Corner radius shared by internal rounded shapes (Toast/Tab/Segmented/
/// LineEdit all round their own internal shape at 4px).
inline constexpr float kCornerRadius = 4.f;
/// Sibling gap shared by the built-in layouts (UILayout/BBox/grid/stack
/// defaults all pass it through).
inline constexpr float kLayoutSpacing = 6.f;
/// Generic hit-target slack used to inflate a small clickable rect
/// (Slider thumb hit rect grows by this on every side).
inline constexpr float kHitSlack = 4.f;

// -- Virtualization ---------------------------------------------------------

/// Default widget-pool capacity of UIVirtualizationEngine.
inline constexpr std::size_t kVirtualPoolSize = 64;
/// Extra rows kept alive past each edge of the visible range.
inline constexpr std::size_t kVirtualBuffer = 2;

// -- Slider -----------------------------------------------------------------

inline constexpr float kSliderThumb = 16.f;
inline constexpr float kSliderTrack = 4.f;

// -- Panel ------------------------------------------------------------------

inline constexpr float kPanelTitleBar = 28.f;
inline constexpr float kPanelInset = 4.f;
/// Horizontal padding of the title text inside the title bar.
inline constexpr float kPanelTitlePad = 6.f;
/// Per-channel brighten delta applied to the title bar while dragging.
inline constexpr int kPanelDragBoost = 40;

// -- LineEdit -----------------------------------------------------------------

inline constexpr float kLineEditPadX = 8.f;
inline constexpr float kLineEditPadY = 5.f;
inline constexpr float kLineEditCaret = 2.f;

// -- ComboBox -----------------------------------------------------------------

inline constexpr float kComboPopupWidth = 180.f;
inline constexpr float kComboItemHeight = 26.f;
inline constexpr float kComboItemSpacing = 3.f;
inline constexpr unsigned kComboFontSize = 16u;
/// Chrome allowance added to the popup content height, so the panel's 1px
/// border does not sit on top of the first/last row. The rows themselves are
/// inset-free (UIPanel::setContentInset(0)), so this is the only thing
/// keeping panel body visible past the row stack.
inline constexpr float kComboPopupSlack = 2.f;
/// Gap between the down-arrow marker and the face's content-rect edge.
inline constexpr float kComboArrowGap = 4.f;
/// Minimum arrow-marker height; below this the triangle gets illegible.
inline constexpr float kComboArrowMin = 6.f;
/// Per-side padding of the collapsed-face label (extra height above the
/// item rows is the same inset).
inline constexpr float kComboFacePad = 4.f;

// -- Tab widget -----------------------------------------------------------------

inline constexpr float kTabBarThickness = 28.f;
inline constexpr float kTabInset = 2.f;
inline constexpr unsigned kTabFontSize = 13u;

// -- Segmented control ------------------------------------------------------------

/// Inset of the selected-segment indicator.
inline constexpr float kSegmentInset = 2.f;

// -- Toast -----------------------------------------------------------------------

inline constexpr float kToastPadX = 12.f;
inline constexpr float kToastPadY = 7.f;
inline constexpr float kToastMaxWidth = 420.f;
inline constexpr float kToastStackGap = 6.f;
inline constexpr int kToastMaxStack = 5;
inline constexpr float kToastFadeIn = 0.15f;
inline constexpr float kToastFadeOut = 0.3f;
inline constexpr float kToastSlide = 0.25f;
inline constexpr float kToastHold = 2.f;
inline constexpr float kToastScroll = 40.f;
/// Lower bound guarding zero/negative animation durations in the phase
/// state machine (divide-by-duration at ~0 -> 1ms floor).
inline constexpr float kToastMinDuration = 1e-3f;

// -- Table / Tree / List --------------------------------------------------------

inline constexpr float kTableRowHeight = 24.f;
inline constexpr float kTreeRowHeight = 20.f;
inline constexpr float kListItemHeight = 22.f;
inline constexpr float kTreeIndent = 16.f;
inline constexpr float kTreeArrow = 10.f;
/// Optical nudge: geometric ink-centering reads ~1px high for the CJK UI
/// font in tight rows; built-in cell text shifts down by this much.
inline constexpr float kCellTextNudge = 1.f;
/// Right inset keeping the LAST column's values off the table border.
inline constexpr float kTableLastColumnInset = 8.f;
/// Minimum effective row height -- guards a zero/negative style rowHeight.
inline constexpr float kTableRowMinHeight = 1.f;

// -- RadioButton -----------------------------------------------------------------

/// Inner-dot inset inside the ring stroke (radius gap on top of the
/// outline thickness).
inline constexpr float kRadioDotInset = 2.f;

// -- Context menu -----------------------------------------------------------------

inline constexpr float kContextMenuItemHeight = 26.f;
/// Vertical gap between menu item rows.
inline constexpr float kContextMenuItemGap = 3.f;
/// Horizontal padding added to the widest item text for the menu width.
inline constexpr float kContextMenuPadX = 18.f;
/// Minimum text-width floor before real measurement (title fallback).
inline constexpr float kContextMenuMinTextW = 40.f;
/// Menu title font size (panel title bar).
inline constexpr unsigned kContextMenuTitleFont = 16u;
/// Item label font size.
inline constexpr unsigned kContextMenuItemFont = 18u;
/// Probe font size used to measure title/item text for auto-fit.
inline constexpr unsigned kContextMenuMeasureFont = 14u;

// -- Misc widget metrics ------------------------------------------------------------

/// Icon-to-text gap inside UIImageButton.
inline constexpr float kImageButtonGap = 4.f;
/// Default slider widget size (horizontal).
inline constexpr float kSliderWidth = 120.f;
inline constexpr float kSliderHeight = 24.f;

// -- Base widget animation ------------------------------------------------------------

/// Hover scale target for interactive widgets (overridden per style via
/// UIWidgetStyle::hoverScale).
inline constexpr float kHoverScale = 1.01f;
/// Hover scale tween duration (seconds).
inline constexpr float kHoverTweenDuration = 0.15f;
/// State-color blend duration (seconds).
inline constexpr float kColorTweenDuration = 0.25f;

// -- ProgressBar ---------------------------------------------------------------

/// Seconds per half-sweep of the indeterminate (marquee) animation; a
/// style field on UIProgressBarStyle so themes can retune it.
inline constexpr float kMarqueePeriod = 0.8f;

// -- Sizing epsilon ---------------------------------------------------------------------

/// Tolerance around percent(100) that still resolves as FitParent.
inline constexpr float kFitParentEpsilon = 0.5f;

/// Per-axis tolerance for the widget-size short circuits in
/// UIWidget::setSize / setFixedSize / applyAssignedSize. Exact float
/// comparison there turns sub-pixel layout jitter into a redundant
/// setSize + onChildResized() every frame (UI-P3-3); layout arithmetic
/// (percent / flex / stretch chains) makes 1/256-px drift normal, so
/// compare with a tolerance instead.
inline constexpr float kSizeEpsilon = 0.01f;

} // namespace loom::ui::sizes
