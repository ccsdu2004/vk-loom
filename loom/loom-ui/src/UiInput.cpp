#include <loom_ext/ui/UiInput.h>

#include <cmath>

namespace loom::ui {
namespace {

Vec2i toPixel(const loom::Window& window, const loom::MouseState& mouse) {
    return mapWindowPointToFramebuffer(
        {static_cast<float>(mouse.x), static_cast<float>(mouse.y)},
        {static_cast<float>(window.windowWidth()),
         static_cast<float>(window.windowHeight())},
        {static_cast<float>(window.width()), static_cast<float>(window.height())});
}

void addButtonEvents(std::vector<Event>& events, const loom::Window& window,
                     const loom::MouseState& mouse, Mouse::Button button,
                     const loom::MouseButtonState& state) {
    const Vec2i position = toPixel(window, mouse);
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

Vec2i mapWindowPointToFramebuffer(Vec2 point, Vec2 window_size,
                                  Vec2 framebuffer_size) noexcept {
    const float scale_x =
        window_size.x > 0.0f ? framebuffer_size.x / window_size.x : 1.0f;
    const float scale_y =
        window_size.y > 0.0f ? framebuffer_size.y / window_size.y : 1.0f;
    return {static_cast<int>(std::lround(point.x * scale_x)),
            static_cast<int>(std::lround(point.y * scale_y))};
}

std::vector<Event> pollWindowEvents(const loom::Window& window) {
    std::vector<Event> events;
    const loom::MouseState& mouse = window.mouseState();
    const Vec2i position = toPixel(window, mouse);

    if (mouse.delta_x != 0.0 || mouse.delta_y != 0.0) {
        Event event;
        event.kind = Event::Kind::MouseMoved;
        event.mouse_moved.position = position;
        events.push_back(event);
    }

    addButtonEvents(events, window, mouse, Mouse::Button::Left, mouse.left);
    addButtonEvents(events, window, mouse, Mouse::Button::Right, mouse.right);
    addButtonEvents(events, window, mouse, Mouse::Button::Middle, mouse.middle);

    for (int code = 32; code <= 348; ++code) {
        const auto key = static_cast<loom::Key>(code);
        if (!window.keyState(key).pressed) {
            continue;
        }
        Event key_event;
        key_event.kind = Event::Kind::KeyPressed;
        key_event.key_pressed.code = static_cast<std::uint16_t>(code);
        events.push_back(key_event);
    }

    for (char32_t codepoint : window.textInput()) {
        Event text_event;
        text_event.kind = Event::Kind::TextEntered;
        text_event.text_entered.unicode = static_cast<std::uint32_t>(codepoint);
        events.push_back(text_event);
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
