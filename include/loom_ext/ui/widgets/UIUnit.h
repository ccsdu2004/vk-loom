#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <cstdint>

namespace loom::ui
{

/// Units for responsive layout sizing.
enum class UIUnitType : std::uint8_t
{
    Pixels,     // Absolute pixel value
    Percent,    // Percentage of parent container
    Flex,       // Proportional share of remaining space
    Natural,    // Content-determined (text bounds, etc.)
};

/// A dimension value with its unit type.
struct UIUnit
{
    UIUnitType type = UIUnitType::Natural;
    float value = 0.f;

    static UIUnit px(float v)       noexcept { return {UIUnitType::Pixels, v}; }
    static UIUnit percent(float v)  noexcept { return {UIUnitType::Percent, v}; }
    static UIUnit flex(float v)     noexcept { return {UIUnitType::Flex, v}; }
    static UIUnit natural()         noexcept { return {UIUnitType::Natural, 0.f}; }

    /// Resolve to a fixed pixel value against an available size.
    /// - Pixels  : returns the literal value.
    /// - Percent : returns `available * value / 100`.
    /// - Natural : returns 0 (caller should consult naturalSize separately).
    /// - Flex    : returns 0 (caller must distribute remaining space
    ///             separately -- semantics differ per layout, e.g. UIBox
    ///             splits proportionally to `value`, UIStackLayout fills
    ///             the whole base size for its single visible page).
    float resolve(float available) const noexcept
    {
        switch (type)
        {
        case UIUnitType::Pixels:  return value;
        case UIUnitType::Percent: return available * value / 100.f;
        default:                  return 0.f; // Natural / Flex
        }
    }
};

} // namespace loom::ui
