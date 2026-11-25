#pragma once

#include "UiTypes.h"

#include <cstdint>
#include <type_traits>

namespace loom::ui {

namespace Mouse {
enum class Button : std::uint8_t { Left, Right, Middle };
}  // namespace Mouse

// Key codes follow GLFW's stable values, matching loom::Key.
using Key = std::uint16_t;

/// Engine-neutral UI event. The layout is intentionally close to SFML 3's
/// event API (`is<T>()` / `getIf<T>()`) so the upstream widget code ports
/// without rewriting its event decoders.
struct Event {
    enum class Kind : std::uint8_t {
        None,
        MouseMoved,
        MouseButtonPressed,
        MouseButtonReleased,
        MouseWheelScrolled,
        TextEntered,
        KeyPressed,
        KeyReleased,
    };

    struct MouseMoved {
        Vec2i position{0, 0};
    };
    struct MouseButtonPressed {
        Mouse::Button button = Mouse::Button::Left;
        Vec2i position{0, 0};
    };
    struct MouseButtonReleased {
        Mouse::Button button = Mouse::Button::Left;
        Vec2i position{0, 0};
    };
    struct MouseWheelScrolled {
        float delta = 0.0f;
        Vec2i position{0, 0};
    };
    struct TextEntered {
        std::uint32_t unicode = 0;
    };
    struct KeyPressed {
        Key code = 0;
        bool repeat = false;
    };
    struct KeyReleased {
        Key code = 0;
    };

    Kind kind = Kind::None;

    MouseMoved mouse_moved{};
    MouseButtonPressed mouse_button_pressed{};
    MouseButtonReleased mouse_button_released{};
    MouseWheelScrolled mouse_wheel_scrolled{};
    TextEntered text_entered{};
    KeyPressed key_pressed{};
    KeyReleased key_released{};

    template <typename T>
    bool is() const noexcept {
        return getIf<T>() != nullptr;
    }

    template <typename T>
    const T* getIf() const noexcept {
        if constexpr (std::is_same_v<T, MouseMoved>) {
            return kind == Kind::MouseMoved ? &mouse_moved : nullptr;
        } else if constexpr (std::is_same_v<T, MouseButtonPressed>) {
            return kind == Kind::MouseButtonPressed ? &mouse_button_pressed
                                                    : nullptr;
        } else if constexpr (std::is_same_v<T, MouseButtonReleased>) {
            return kind == Kind::MouseButtonReleased ? &mouse_button_released
                                                     : nullptr;
        } else if constexpr (std::is_same_v<T, MouseWheelScrolled>) {
            return kind == Kind::MouseWheelScrolled ? &mouse_wheel_scrolled
                                                    : nullptr;
        } else if constexpr (std::is_same_v<T, TextEntered>) {
            return kind == Kind::TextEntered ? &text_entered : nullptr;
        } else if constexpr (std::is_same_v<T, KeyPressed>) {
            return kind == Kind::KeyPressed ? &key_pressed : nullptr;
        } else if constexpr (std::is_same_v<T, KeyReleased>) {
            return kind == Kind::KeyReleased ? &key_released : nullptr;
        }
        return nullptr;
    }
};

}  // namespace loom::ui
