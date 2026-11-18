#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace loom::ui {

using Vec2 = glm::vec2;
using Vec2i = glm::ivec2;
using Vec2u = glm::uvec2;
using String = std::string;

/// Axis-aligned rectangle in UI pixels. Field names mirror SFML's
/// sf::FloatRect so the upstream widget code ports with minimal changes.
struct Rect {
    Vec2 position{0.0f, 0.0f};
    Vec2 size{0.0f, 0.0f};

    constexpr Rect() = default;
    constexpr Rect(const Vec2& p, const Vec2& s) : position(p), size(s) {}
    constexpr Rect(float x, float y, float w, float h)
        : position{x, y}, size{w, h} {}

    constexpr float left() const noexcept { return position.x; }
    constexpr float top() const noexcept { return position.y; }
    constexpr float width() const noexcept { return size.x; }
    constexpr float height() const noexcept { return size.y; }
    constexpr float right() const noexcept { return position.x + size.x; }
    constexpr float bottom() const noexcept { return position.y + size.y; }

    constexpr Vec2 center() const noexcept {
        return {position.x + size.x * 0.5f, position.y + size.y * 0.5f};
    }

    constexpr bool contains(const Vec2& point) const noexcept {
        return point.x >= position.x && point.x <= right() &&
               point.y >= position.y && point.y <= bottom();
    }

    constexpr bool contains(float x, float y) const noexcept {
        return contains(Vec2{x, y});
    }

    constexpr bool intersects(const Rect& other) const noexcept {
        return left() < other.right() && right() > other.left() &&
               top() < other.bottom() && bottom() > other.top();
    }

    constexpr Rect intersect(const Rect& other) const noexcept {
        const float l = std::max(left(), other.left());
        const float t = std::max(top(), other.top());
        const float r = std::min(right(), other.right());
        const float b = std::min(bottom(), other.bottom());
        if (r <= l || b <= t) {
            return {{l, t}, {0.0f, 0.0f}};
        }
        return {{l, t}, {r - l, b - t}};
    }
};

/// Integer rectangle used by nine-slice texture slicing.
struct IntRect {
    Vec2i position{0, 0};
    Vec2i size{0, 0};

    constexpr IntRect() = default;
    constexpr IntRect(const Vec2i& p, const Vec2i& s) : position(p), size(s) {}
    constexpr IntRect(int x, int y, int w, int h)
        : position{x, y}, size{w, h} {}
};

/// 8-bit RGBA colour. Values are treated as sRGB by the UI renderer.
struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr Color() = default;
    constexpr Color(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                    std::uint8_t alpha = 255)
        : r(red), g(green), b(blue), a(alpha) {}

    static constexpr Color rgb(std::uint8_t red, std::uint8_t green,
                               std::uint8_t blue) noexcept {
        return {red, green, blue, 255};
    }

    constexpr glm::vec4 toFloat() const noexcept {
        constexpr float kScale = 1.0f / 255.0f;
        return {static_cast<float>(r) * kScale, static_cast<float>(g) * kScale,
                static_cast<float>(b) * kScale,
                static_cast<float>(a) * kScale};
    }

    constexpr bool operator==(const Color& other) const noexcept {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    constexpr bool operator!=(const Color& other) const noexcept {
        return !(*this == other);
    }

    static const Color Black;
    static const Color White;
    static const Color Red;
    static const Color Green;
    static const Color Blue;
    static const Color Yellow;
    static const Color Magenta;
    static const Color Cyan;
    static const Color Transparent;
};

inline const Color Color::Black{0, 0, 0, 255};
inline const Color Color::White{255, 255, 255, 255};
inline const Color Color::Red{255, 0, 0, 255};
inline const Color Color::Green{0, 255, 0, 255};
inline const Color Color::Blue{0, 0, 255, 255};
inline const Color Color::Yellow{255, 255, 0, 255};
inline const Color Color::Magenta{255, 0, 255, 255};
inline const Color Color::Cyan{0, 255, 255, 255};
inline const Color Color::Transparent{0, 0, 0, 0};

/// Minimal 2D affine transform used by the hover-scale animation. The
/// transformation is applied as `p' = scale * p + translation`.
struct Transform2D {
    Vec2 scale_factor{1.0f, 1.0f};
    Vec2 translation{0.0f, 0.0f};

    static const Transform2D Identity;

    void translate(const Vec2& offset) noexcept { translation += offset; }

    void scale(const Vec2& factor) noexcept { scale_factor *= factor; }

    void scaleBy(const Vec2& factor) noexcept { scale_factor *= factor; }

    Vec2 transformPoint(const Vec2& point) const noexcept {
        return {point.x * scale_factor.x + translation.x,
                point.y * scale_factor.y + translation.y};
    }
};

inline const Transform2D Transform2D::Identity{};

/// Small shape value used by UIWidget's geometry state. It deliberately
/// exposes the subset of the upstream SFML shape API the widget code uses.
class RoundedRectShape {
public:
    RoundedRectShape() = default;

    void setPosition(const Vec2& position) noexcept { position_ = position; }
    const Vec2& getPosition() const noexcept { return position_; }

    void setSize(const Vec2& size) noexcept { size_ = size; }
    const Vec2& getSize() const noexcept { return size_; }

    void setCornersRadius(float radius) noexcept { corner_radius_ = radius; }
    float getCornersRadius() const noexcept { return corner_radius_; }

    void setFillColor(const Color& color) noexcept { fill_ = color; }
    const Color& getFillColor() const noexcept { return fill_; }

    Rect getGlobalBounds() const noexcept { return {position_, size_}; }

private:
    Vec2 position_{0.0f, 0.0f};
    Vec2 size_{0.0f, 0.0f};
    float corner_radius_ = 0.0f;
    Color fill_{255, 255, 255, 255};
};

/// Temporary rendering-state carrier. The P2 renderer will carry clip and
/// transform state here; P1 only needs the type to exist so the ported
/// widget signatures stay stable.
struct RenderStates {
    static const RenderStates Default;
};

inline const RenderStates RenderStates::Default{};

}  // namespace loom::ui
