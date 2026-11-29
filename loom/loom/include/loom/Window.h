#pragma once

#include <loom/Export.h>

#include <loom/Error.h>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>
#include <string>

namespace loom {

using NativeWindowHandle = void*;

struct LOOM_API WindowDesc {
    std::string title = "Loom";
    uint32_t    width = 1280;
    uint32_t    height = 720;
    bool        resizable = true;
    bool        fullscreen = false;
    // When false the window is created hidden. Renderer shows it automatically
    // after the first frame has been recorded, which avoids a white window
    // while the device, assets and pipelines are initialized. Window-only
    // callers must call Window::show() themselves.
    bool        visible = false;
};

struct LOOM_API DpiScale {
    float x = 1.0f;
    float y = 1.0f;
};

struct LOOM_API KeyState {
    bool down = false;
    bool pressed = false;
    bool released = false;
};

// Raw keyboard snapshot. Values follow the stable GLFW key codes so the
// platform layer can forward them without a lookup table.
enum class Key : uint16_t {
    Unknown = 0,
    Space = 32,
    Apostrophe = 39,
    Comma = 44,
    Minus = 45,
    Period = 46,
    Slash = 47,
    Num0 = 48, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Semicolon = 59,
    Equal = 61,
    A = 65, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    LeftBracket = 91,
    Backslash = 92,
    RightBracket = 93,
    Grave = 96,
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262,
    Left = 263,
    Down = 264,
    Up = 265,
    PageUp = 266,
    PageDown = 267,
    Home = 268,
    End = 269,
    CapsLock = 280,
    F1 = 290, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    LeftShift = 340,
    LeftControl = 341,
    LeftAlt = 342,
    LeftSuper = 343,
    RightShift = 344,
    RightControl = 345,
    RightAlt = 346,
    RightSuper = 347,
};

struct LOOM_API MouseButtonState {
    bool down = false;
    bool pressed = false;
    bool released = false;
};

struct LOOM_API MouseState {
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

class LOOM_API Window {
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
    void requestClose();

    // Window visibility. Windows are created hidden by default (see
    // WindowDesc::visible); Renderer shows them automatically after the first
    // recorded frame. These calls are idempotent.
    void show();
    void hide();
    bool visible() const noexcept;

    // Window client size. The platform may adjust for DPI; pollEvents()
    // refreshes the framebuffer size reported by width()/height().
    void setSize(uint32_t width, uint32_t height);

    // Fullscreen uses the primary monitor. Disabling restores the previous
    // windowed position and size.
    void setFullscreen(bool fullscreen);
    bool fullscreen() const noexcept;

    // Window content scale (DPI). Refreshed by pollEvents().
    DpiScale contentScale() const noexcept;
    bool minimized() const noexcept;

    // Framebuffer size in pixels; suitable for swapchain extent.
    uint32_t width() const noexcept;
    uint32_t height() const noexcept;

    // Content size in window/screen coordinates. The ratio to width()/height()
    // maps cursor coordinates to framebuffer pixels on high-DPI displays.
    uint32_t windowWidth() const noexcept;
    uint32_t windowHeight() const noexcept;

    // Mouse state accumulated since the latest pollEvents(). delta_x /
    // delta_y, scroll and pressed / released are reset at the start of each
    // pollEvents(); down and the cursor position persist.
    const MouseState& mouseState() const noexcept;

    // Keyboard state accumulated since the latest pollEvents(). pressed /
    // released are transient; down persists.
    KeyState keyState(Key key) const noexcept;

    // UTF-32 code points committed by the platform text input (including
    // IME commits) since the latest pollEvents().
    std::span<const char32_t> textInput() const noexcept;

    // Backend-specific top-level window object (GLFWwindow* on the current
    // GLFW implementation).
    NativeWindowHandle nativeHandle() const noexcept;

    // Platform-native window handle when the backend exposes one (HWND on
    // Windows); otherwise returns nativeHandle(). Null when unavailable.
    NativeWindowHandle nativeWindowHandle() const noexcept;

private:
    struct Impl;

    explicit Window(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
