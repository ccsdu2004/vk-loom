#pragma once

#include <loom/Error.h>

#include <cstdint>
#include <memory>
#include <string>

namespace loom {

using NativeWindowHandle = void*;

struct WindowDesc {
    std::string title = "Loom";
    uint32_t    width = 1280;
    uint32_t    height = 720;
    bool        resizable = true;
};

struct MouseButtonState {
    bool down = false;
    bool pressed = false;
    bool released = false;
};

struct MouseState {
    double x = 0.0;
    double y = 0.0;
    double delta_x = 0.0;
    double delta_y = 0.0;
    double scroll_x = 0.0;
    double scroll_y = 0.0;
    MouseButtonState left;
    MouseButtonState right;
    MouseButtonState middle;
};

class Window {
public:
    // GLFW-backed. Create, poll and destroy the window on the thread that owns
    // the platform event loop (normally the main thread).
    static Expected<Window, Error> create(WindowDesc desc);

    ~Window();

    Window(Window&&) noexcept;
    Window& operator=(Window&&) noexcept;

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool isOpen() const noexcept;
    void pollEvents();

    // Framebuffer size in pixels; suitable for swapchain extent.
    uint32_t width() const noexcept;
    uint32_t height() const noexcept;

    // Mouse state accumulated since the latest pollEvents(). delta_x /
    // delta_y, scroll and pressed / released are reset at the start of each
    // pollEvents(); down and the cursor position persist.
    const MouseState& mouseState() const noexcept;

    NativeWindowHandle nativeHandle() const noexcept;

private:
    struct Impl;

    explicit Window(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
