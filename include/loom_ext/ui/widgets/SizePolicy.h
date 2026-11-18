#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/widgets/UIUnit.h>

namespace loom::ui
{

/// Intent-driven sizing mode for a single axis.
enum class SizeMode : std::uint8_t
{
    Natural,    // Content-determined (text/image intrinsic size)
    Fixed,      // Fixed pixels; layout reads but never writes
    FitParent,  // Fill available space (percent 100%)
    Flex,       // Proportional share of remaining space
    Percent     // Explicit percentage of parent
};

/// Declarative sizing policy for both axes.
/// Reads clearly at a glance: is the widget fixed, flex, or content-driven?
struct SizePolicy
{
    SizeMode widthMode  = SizeMode::Natural;
    SizeMode heightMode = SizeMode::Natural;
    float widthValue    = 0.f;
    float heightValue   = 0.f;

    // -- Factory methods -------------------------------------

    static SizePolicy natural()
    {
        return {SizeMode::Natural, SizeMode::Natural, 0.f, 0.f};
    }

    static SizePolicy fixed(float w, float h)
    {
        return {SizeMode::Fixed, SizeMode::Fixed, w, h};
    }

    static SizePolicy fixedWidth(float w)
    {
        return {SizeMode::Fixed, SizeMode::Natural, w, 0.f};
    }

    static SizePolicy fixedHeight(float h)
    {
        return {SizeMode::Natural, SizeMode::Fixed, 0.f, h};
    }

    static SizePolicy fillParent()
    {
        return {SizeMode::FitParent, SizeMode::FitParent, 0.f, 0.f};
    }

    static SizePolicy flex(float w = 1.f, float h = 1.f)
    {
        return {SizeMode::Flex, SizeMode::Flex, w, h};
    }

    static SizePolicy percent(float w, float h)
    {
        return {SizeMode::Percent, SizeMode::Percent, w, h};
    }

    // -- Conversion helpers (internal) -----------------------

    /// Convert a SizeMode into a UIUnit.
    /// @param fixedPixels  pixel value for Fixed mode axes.
    static UIUnit toUnit(SizeMode mode, float value, float fixedPixels = 0.f)
    {
        switch (mode)
        {
        case SizeMode::Fixed:     return UIUnit::px(fixedPixels);
        case SizeMode::FitParent: return UIUnit::percent(100.f);
        case SizeMode::Flex:      return UIUnit::flex(value > 0.f ? value : 1.f);
        case SizeMode::Percent:   return UIUnit::percent(value);
        case SizeMode::Natural:
        default:                  return UIUnit::natural();
        }
    }

    /// Derive SizeMode from a UIUnit.
    static SizeMode modeFromUnit(const UIUnit& u)
    {
        switch (u.type)
        {
        case UIUnitType::Pixels:  return SizeMode::Fixed;
        case UIUnitType::Percent: return (u.value >= 100.f - sizes::kFitParentEpsilon
                                              && u.value <= 100.f + sizes::kFitParentEpsilon)
                                            ? SizeMode::FitParent : SizeMode::Percent;
        case UIUnitType::Flex:    return SizeMode::Flex;
        case UIUnitType::Natural:
        default:                  return SizeMode::Natural;
        }
    }
};

} // namespace loom::ui
