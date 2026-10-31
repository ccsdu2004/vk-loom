#pragma once

#include <loom/error.h>

#include <cstdint>
#include <string>

namespace loom {

using NativeWindowHandle = void*;

struct WindowDesc {
    std::string title = "Loom";
    uint32_t    width = 1280;
    uint32_t    height = 720;
    bool        resizable = true;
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

    bool is_open() const noexcept;
    void poll_events();

    // Framebuffer size in pixels; suitable for swapchain extent.
    uint32_t width() const noexcept;
    uint32_t height() const noexcept;

    NativeWindowHandle native_handle() const noexcept;

private:
    Window(void* handle, uint32_t width, uint32_t height) noexcept;

    void destroy() noexcept;
    void update_size_impl(uint32_t width, uint32_t height) noexcept;

    void*    handle_ = nullptr;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
};

}  // namespace loom
