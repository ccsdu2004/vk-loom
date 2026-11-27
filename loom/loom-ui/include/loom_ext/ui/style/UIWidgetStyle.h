#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/Predef.h>
#include <loom_ext/ui/widgets/UIWidget.h>
#include <loom_ext/ui/style/WidgetOutline.h>
#include <loom_ext/ui/style/Background.h>
#include <loom_ext/ui/style/UIColors.h>
#include <loom_ext/ui/style/UISizes.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tinyxml2
{
class XMLElement;
}

namespace loom::ui
{

struct WidgetStateStyle;   // style/UIWidgetStateStyle.h

/// Base class for per-widget-type styles.
///
/// Concrete -- instantiate directly for simple widgets (Label, Box, Line,
/// MiniMap) or subclass for types that need additional fields.
///
/// Carries a base fill color per interaction state plus common visual
/// properties (outline, corner radius) shared by most widget types.
///
/// Downcast the resolved style via UIWidget::styleAs<T>() (dynamic_cast
/// semantics -- null on missing or foreign types), e.g.:
///   if (auto* s = widget.styleAs<UITableStyle>())
class LOOM_UI_API UIWidgetStyle
{
public:
    explicit UIWidgetStyle(WidgetType type);
    virtual ~UIWidgetStyle() = default;

    /// Concrete -- returns the type set at construction.
    /// Subclasses may override for compile-time-constant return.
    virtual WidgetType styleType() const { return type_; }

    /// Compile-time type constant for styleAs<T>() fast path.
    /// Overridden by each concrete style class.
    static WidgetType staticType() { return WidgetType::Label; }

    /// Deep-copy for polymorphic style storage.
    virtual std::unique_ptr<UIWidgetStyle> clone() const;

    /// Write this widget type's block-level field elements and nested
    /// sub-blocks into @p block (UIStyleSerializer::saveFile). @p def is
    /// the default style used to decide whether a nested sub-block differs
    /// from the default. Base is a no-op: plain styles have no widget-
    /// specific block fields; each concrete style overrides it with its
    /// own fieldTable (plus per-row sub-blocks for the list-like types).
    virtual void writeXmlBlockFields(tinyxml2::XMLElement* block,
                                     const UIWidgetStyle& def) const;

    /// Read this widget type's block-level field elements and nested
    /// sub-blocks from @p el -- the read-side inverse of
    /// writeXmlBlockFields. Base is a no-op; each concrete style overrides
    /// it with its own fieldTable (plus per-row sub-blocks for the list-like
    /// types). A missing key keeps the member's current value (the type
    /// default), matching stylef::applyFields.
    virtual void readXmlBlockFields(const tinyxml2::XMLElement* el);

    /// Text of child element @p key of @p el, or "" when missing. The shared
    /// XML leaf reader for style block sub-fields (used by readXmlBlockFields
    /// overrides and the serializer).
    static std::string childText(const tinyxml2::XMLElement* el, const char* key);

    // -- Background per state (solid colour or texture) --------------
    Background normal{colors::kWidgetNormal};
    Background hover{colors::kWidgetHover};
    Background pressed{colors::kWidgetPressed};
    Background disabled{colors::kWidgetDisabled};

    // -- Select-control indicator fills (CheckBox / RadioButton) -----
    // The two classes keep their body Backgrounds transparent and draw the
    // indicator box/disc from these per-state fills -- identical values,
    // so they live here instead of being duplicated two times.
    Background normalFill{colors::kIndicatorNormal};
    Background hoverFill{colors::kIndicatorHover};
    Background pressedFill{colors::kIndicatorPressed};
    Background disabledFill{colors::kWidgetDisabled};

    // -- Common visual properties (optional -- subclass or XML may override) -
    // cornerRadius dual-track: base outline->cornerRadius rounds outline
    // shapes (Slider/ProgressBar/Table); the styles' own float cornerRadius
    // fields round their internal fill shapes (CheckBox/LineEdit/Tab...).
    //
    // The member is optional on purpose: 12 of the 14 concrete styles render
    // a real outline and engage it, but ComboBox and TreeWidget styles have
    // no outline visual -- an engaged-by-default member would write a
    // spurious border into their XML blocks and paint a ring around widgets
    // that were designed without one (NEW-05).
    std::optional<WidgetOutline> outline;

    /// Hover scale factor for interactive widgets; falls back to the
    /// built-in 1.02 when unset. XML: <State name="hover"><hoverScale>...
    std::optional<float> hoverScale;

    /// Optional base text colour for text-bearing widgets without a
    /// per-widget override (UILabel, UIProgressBar label). XML:
    /// <State name="normal"><textColor>...
    std::optional<Color> textColor;

    /// Optional checked-state background for CheckBox/RadioButton.
    std::optional<Background> checked;

    /// Resource key of the label font; empty means the built-in
    /// uwe::render::font::kUI. A non-empty value lets a theme point a
    /// widget at a different font table entry without touching code.
    /// XML: <fontKey>...
    std::string fontKey;

    // -- Per-state text colors (shared by text-bearing widgets) ----
    // Button/CheckBox/ComboBox/RadioButton share these exact values;
    // LineEdit shadows only pressedText (200 instead of 180).
    Color normalText{colors::kText};
    Color hoverText{colors::kWhite};
    Color pressedText{colors::kTextPressed};
    Color disabledText{colors::kTextDisabled};

    /// Per-state text colour for the widget's interaction state. @p state
    /// uses the UIWidget::State index order (0=Normal .. 3=Disabled);
    /// callers pass `static_cast<int>(widget.currentState())`. Inline like
    /// the pickers below so this header keeps no dependency on
    /// UIWidget::State.
    const Color& textForState(int state) const
    {
        switch (state)
        {
        case 1:  return hoverText;
        case 2:  return pressedText;
        case 3:  return disabledText;
        default: return normalText;
        }
    }

    /// Per-state fill/outline pickers by state index (0..3 == the
    /// UIWidget::State order the serializer walks with kStateByIndex).
    /// They live here rather than as free switch helpers so style headers
    /// keep no dependency on UIWidget::State; widget-facing code uses
    /// textForState / WidgetOutlineStates::forState instead.
    Background& fillForState(int state)
    {
        switch (state)
        {
        case 1:  return hover;
        case 2:  return pressed;
        case 3:  return disabled;
        default: return normal;
        }
    }

    const Background& fillForState(int state) const
    {
        switch (state)
        {
        case 1:  return hover;
        case 2:  return pressed;
        case 3:  return disabled;
        default: return normal;
        }
    }

    /// Select-control indicator fill (normalFill/hoverFill/...); the base
    /// members double as the select fills for CheckBox/RadioButton. The
    /// non-const overload lets callers keep a mutable pointer through
    /// checked-state override paths.
    Background& selectFillForState(int state)
    {
        switch (state)
        {
        case 1:  return hoverFill;
        case 2:  return pressedFill;
        case 3:  return disabledFill;
        default: return normalFill;
        }
    }

    const Background& selectFillForState(int state) const
    {
        switch (state)
        {
        case 1:  return hoverFill;
        case 2:  return pressedFill;
        case 3:  return disabledFill;
        default: return normalFill;
        }
    }

protected:
    /// The widget type set at construction (parameterized subclasses such
    /// as UISliderStyle/UIScrollBarStyle override styleType() to return it).
    WidgetType widgetType() const noexcept { return type_; }

    /// Decode / encode a WidgetStateStyle sub-block (fillColor + textColor),
    /// shared by the table/tree row-state blocks. Textures are not encoded
    /// (matches the row renderer's limits).
    static void readWidgetStateBlock(const tinyxml2::XMLElement* el,
                                     const char* tag, WidgetStateStyle& out);
    static void writeWidgetStateBlock(tinyxml2::XMLElement* el, const char* tag,
                                      const WidgetStateStyle& s,
                                      const WidgetStateStyle& def);

private:
    WidgetType type_;
};

} // namespace loom::ui
