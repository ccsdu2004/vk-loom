#pragma once

#include <loom/error.h>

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

    NativeWindowHandle nativeHandle() const noexcept;

private:
    struct Impl;

    explicit Window(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
