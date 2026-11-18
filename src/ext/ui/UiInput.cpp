#include <loom_ext/ui/UiInput.h>

#include <cmath>

namespace loom::ui {
namespace {

Vec2i toPixel(const loom::MouseState& mouse) {
    return {static_cast<int>(std::lround(mouse.x)),
            static_cast<int>(std::lround(mouse.y))};
}

void addButtonEvents(std::vector<Event>& events, const loom::MouseState& mouse,
                     Mouse::Button button,
                     const loom::MouseButtonState& state) {
    const Vec2i position = toPixel(mouse);
    if (state.pressed) {
        Event event;
        event.kind = Event::Kind::MouseButtonPressed;
        event.mouse_button_pressed.button = button;
        event.mouse_button_pressed.position = position;
        events.push_back(event);
    }
    if (state.released) {
        Event event;
        event.kind = Event::Kind::MouseButtonReleased;
        event.mouse_button_released.button = button;
        event.mouse_button_released.position = position;
        events.push_back(event);
    }
}

}  // namespace

std::vector<Event> pollWindowEvents(const loom::Window& window) {
    std::vector<Event> events;
    const loom::MouseState& mouse = window.mouseState();
    const Vec2i position = toPixel(mouse);

    if (mouse.delta_x != 0.0 || mouse.delta_y != 0.0) {
        Event event;
        event.kind = Event::Kind::MouseMoved;
        event.mouse_moved.position = position;
        events.push_back(event);
    }

    addButtonEvents(events, mouse, Mouse::Button::Left, mouse.left);
    addButtonEvents(events, mouse, Mouse::Button::Right, mouse.right);
    addButtonEvents(events, mouse, Mouse::Button::Middle, mouse.middle);

    const bool shift = window.keyState(loom::Key::LeftShift).down ||
                       window.keyState(loom::Key::RightShift).down;
    const bool ctrl = window.keyState(loom::Key::LeftControl).down ||
                      window.keyState(loom::Key::RightControl).down;
    const bool alt = window.keyState(loom::Key::LeftAlt).down ||
                     window.keyState(loom::Key::RightAlt).down;
    for (int code = 32; code <= 348; ++code) {
        const auto key = static_cast<loom::Key>(code);
        if (!window.keyState(key).pressed) {
            continue;
        }
        Event key_event;
        key_event.kind = Event::Kind::KeyPressed;
        key_event.key_pressed.code = static_cast<std::uint16_t>(code);
        events.push_back(key_event);

        std::uint32_t codepoint = 0;
        if (key >= loom::Key::A && key <= loom::Key::Z) {
            codepoint = static_cast<std::uint32_t>(key);
            codepoint += shift ? 0 : ('a' - 'A');
        } else if (key >= loom::Key::Num0 && key <= loom::Key::Num9) {
            codepoint = static_cast<std::uint32_t>(key);
        } else {
            switch (key) {
                case loom::Key::Space:       codepoint = ' ';  break;
                case loom::Key::Apostrophe:  codepoint = '\''; break;
                case loom::Key::Comma:       codepoint = ',';  break;
                case loom::Key::Minus:       codepoint = '-';  break;
                case loom::Key::Period:      codepoint = '.';  break;
                case loom::Key::Slash:       codepoint = '/';  break;
                case loom::Key::Semicolon:   codepoint = ';';  break;
                case loom::Key::Equal:       codepoint = '=';  break;
                case loom::Key::LeftBracket: codepoint = '[';  break;
                case loom::Key::Backslash:   codepoint = '\\'; break;
                case loom::Key::RightBracket:codepoint = ']';  break;
                case loom::Key::Grave:       codepoint = '`';  break;
                default: break;
            }
        }
        if (codepoint != 0 && !ctrl && !alt) {
            Event text_event;
            text_event.kind = Event::Kind::TextEntered;
            text_event.text_entered.unicode = codepoint;
            events.push_back(text_event);
        }
    }

    if (mouse.scroll_y != 0.0 || mouse.scroll_x != 0.0) {
        Event event;
        event.kind = Event::Kind::MouseWheelScrolled;
        event.mouse_wheel_scrolled.position = position;
        event.mouse_wheel_scrolled.delta = static_cast<float>(
            mouse.scroll_y != 0.0 ? mouse.scroll_y : mouse.scroll_x);
        events.push_back(event);
    }
    return events;
}

}  // namespace loom::ui
