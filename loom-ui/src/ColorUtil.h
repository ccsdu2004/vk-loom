#pragma once

#include <loom_ext/ui/UiTypes.h>

#include <cstdio>
#include <string>

namespace loom::ui::detail {

/// Tiny hex colour conversion used by Background::fromString/toString.
/// Accepts "#RRGGBB" and "#RRGGBBAA" (with or without the leading '#').
inline Color colorFromHex(const std::string& value) {
    std::string text = value;
    if (!text.empty() && text.front() == '#') {
        text.erase(text.begin());
    }
    unsigned int r = 0, g = 0, b = 0, a = 255;
    if (text.size() >= 6) {
        std::sscanf(text.c_str(), "%2x%2x%2x", &r, &g, &b);
    }
    if (text.size() >= 8) {
        std::sscanf(text.c_str() + 6, "%2x", &a);
    }
    return Color{static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g),
                 static_cast<std::uint8_t>(b),
                 static_cast<std::uint8_t>(a)};
}

inline Color colorLerp(const Color& a, const Color& b, float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    const auto mix = [t](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(
            static_cast<float>(x) +
            (static_cast<float>(y) - static_cast<float>(x)) * t);
    };
    return Color{mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)};
}

inline std::string colorToHex(const Color& color) {
    char buffer[10];
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X%02X", color.r,
                  color.g, color.b, color.a);
    return buffer;
}

}  // namespace loom::ui::detail
