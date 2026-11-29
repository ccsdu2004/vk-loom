#include <loom/Window.h>

#include <GLFW/glfw3.h>

#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#include <array>
#include <cstddef>
#include <memory>
#include <mutex>

namespace loom {
namespace {

std::mutex g_glfw_mutex;
std::size_t g_window_count = 0;

bool ensureGlfw() {
    std::lock_guard<std::mutex> lock(g_glfw_mutex);
    if (g_window_count == 0) {
        if (!glfwInit()) {
            return false;
        }
    }
    ++g_window_count;
    return true;
}

void releaseGlfw() {
    std::lock_guard<std::mutex> lock(g_glfw_mutex);
    if (g_window_count == 0) {
        return;
    }
    --g_window_count;
    if (g_window_count == 0) {
        glfwTerminate();
    }
}

Error platformError(const char* fallback) {
    const char* description = nullptr;
    glfwGetError(&description);
    return Error{Error::Code::PlatformInitFailed,
                 description != nullptr ? description : fallback};
}

}  // namespace

struct Window::Impl {
    GLFWwindow* handle_ = nullptr;
    uint32_t    width_ = 0;
    uint32_t    height_ = 0;
    MouseState  mouse_;
    std::array<KeyState, 512> keys_{};
    DpiScale    content_scale_{};
    int         windowed_x_ = 0;
    int         windowed_y_ = 0;
    int         windowed_width_ = 1280;
    int         windowed_height_ = 720;

    void refreshContentScale() noexcept {
        if (handle_ == nullptr) {
            return;
        }
        float x = 1.0f;
        float y = 1.0f;
        glfwGetWindowContentScale(handle_, &x, &y);
        content_scale_ = DpiScale{x > 0.0f ? x : 1.0f, y > 0.0f ? y : 1.0f};
    }
    std::vector<char32_t> text_input_;

    void resetTransient() noexcept {
        mouse_.delta_x = 0.0;
        mouse_.delta_y = 0.0;
        mouse_.scroll_x = 0.0;
        mouse_.scroll_y = 0.0;
        mouse_.left.pressed = false;
        mouse_.left.released = false;
        mouse_.right.pressed = false;
        mouse_.right.released = false;
        mouse_.middle.pressed = false;
        mouse_.middle.released = false;
        for (KeyState& key : keys_) {
            key.pressed = false;
            key.released = false;
        }
        text_input_.clear();
    }

    ~Impl() {
        if (handle_ != nullptr) {
            glfwSetWindowUserPointer(handle_, nullptr);
            glfwDestroyWindow(handle_);
            handle_ = nullptr;
            releaseGlfw();
        }
    }

    void updateSize(uint32_t width, uint32_t height) noexcept {
        width_ = width;
        height_ = height;
    }
};

Expected<Window, Error> Window::create(WindowDesc desc) {
    if (desc.width == 0 || desc.height == 0) {
        return Error{Error::Code::PlatformInitFailed, "window size must be non-zero"};
    }

    auto impl = std::make_unique<Impl>();

    if (!ensureGlfw()) {
        return platformError("glfwInit failed");
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, desc.visible ? GLFW_TRUE : GLFW_FALSE);

    impl->handle_ = glfwCreateWindow(static_cast<int>(desc.width),
                                     static_cast<int>(desc.height),
                                     desc.title.c_str(), nullptr, nullptr);
    if (impl->handle_ == nullptr) {
        Error error = platformError("glfwCreateWindow failed");
        releaseGlfw();
        return error;
    }

    glfwGetWindowPos(impl->handle_, &impl->windowed_x_, &impl->windowed_y_);
    glfwGetWindowSize(impl->handle_, &impl->windowed_width_,
                      &impl->windowed_height_);
    if (desc.fullscreen) {
        if (GLFWmonitor* monitor = glfwGetPrimaryMonitor()) {
            if (const GLFWvidmode* mode = glfwGetVideoMode(monitor)) {
                glfwSetWindowMonitor(impl->handle_, monitor, 0, 0, mode->width,
                                     mode->height, GLFW_DONT_CARE);
            }
        }
    }
    // Switching monitors can force the window visible; preserve the requested
    // visibility until the first frame is ready.
    if (!desc.visible) {
        glfwHideWindow(impl->handle_);
    }
    impl->refreshContentScale();

    int framebuffer_width = 0;
    int framebuffer_height = 0;
    glfwGetFramebufferSize(impl->handle_, &framebuffer_width, &framebuffer_height);
    if (framebuffer_width <= 0 || framebuffer_height <= 0) {
        glfwGetWindowSize(impl->handle_, &framebuffer_width, &framebuffer_height);
    }

    impl->width_ = framebuffer_width > 0 ? static_cast<uint32_t>(framebuffer_width)
                                         : desc.width;
    impl->height_ = framebuffer_height > 0 ? static_cast<uint32_t>(framebuffer_height)
                                           : desc.height;

    glfwSetWindowUserPointer(impl->handle_, impl.get());
    glfwSetFramebufferSizeCallback(
        impl->handle_, [](GLFWwindow* glfw_window, int width, int height) {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(glfw_window));
            if (impl != nullptr) {
                impl->updateSize(static_cast<uint32_t>(width),
                                 static_cast<uint32_t>(height));
            }
        });

    double cursor_x = 0.0;
    double cursor_y = 0.0;
    glfwGetCursorPos(impl->handle_, &cursor_x, &cursor_y);
    impl->mouse_.x = cursor_x;
    impl->mouse_.y = cursor_y;

    glfwSetCursorPosCallback(
        impl->handle_, [](GLFWwindow* glfw_window, double x, double y) {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(glfw_window));
            if (impl != nullptr) {
                impl->mouse_.delta_x += x - impl->mouse_.x;
                impl->mouse_.delta_y += y - impl->mouse_.y;
                impl->mouse_.x = x;
                impl->mouse_.y = y;
            }
        });

    glfwSetMouseButtonCallback(
        impl->handle_, [](GLFWwindow* glfw_window, int button, int action,
                          int) {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(glfw_window));
            if (impl == nullptr) {
                return;
            }
            MouseButtonState* state = nullptr;
            switch (button) {
                case GLFW_MOUSE_BUTTON_LEFT:
                    state = &impl->mouse_.left;
                    break;
                case GLFW_MOUSE_BUTTON_RIGHT:
                    state = &impl->mouse_.right;
                    break;
                case GLFW_MOUSE_BUTTON_MIDDLE:
                    state = &impl->mouse_.middle;
                    break;
                default:
                    break;
            }
            if (state == nullptr) {
                return;
            }
            if (action == GLFW_PRESS) {
                state->down = true;
                state->pressed = true;
            } else if (action == GLFW_RELEASE) {
                state->down = false;
                state->released = true;
            }
        });

    glfwSetKeyCallback(
        impl->handle_, [](GLFWwindow* glfw_window, int key, int,
                          int action, int) {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(glfw_window));
            if (impl == nullptr || key < 0 ||
                static_cast<size_t>(key) >= impl->keys_.size()) {
                return;
            }
            KeyState& state = impl->keys_[static_cast<size_t>(key)];
            if (action == GLFW_PRESS) {
                state.down = true;
                state.pressed = true;
            } else if (action == GLFW_RELEASE) {
                state.down = false;
                state.released = true;
            }
        });

    glfwSetCharCallback(impl->handle_,
        [](GLFWwindow* glfw_window, unsigned int codepoint) {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(glfw_window));
            if (impl != nullptr) {
                impl->text_input_.push_back(static_cast<char32_t>(codepoint));
            }
        });

    glfwSetScrollCallback(
        impl->handle_, [](GLFWwindow* glfw_window, double xoffset,
                          double yoffset) {
            auto* impl = static_cast<Impl*>(glfwGetWindowUserPointer(glfw_window));
            if (impl != nullptr) {
                impl->mouse_.scroll_x += xoffset;
                impl->mouse_.scroll_y += yoffset;
            }
        });

    return Window(std::move(impl));
}

Window::Window(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Window::~Window() = default;

Window::Window(Window&&) noexcept = default;

Window& Window::operator=(Window&&) noexcept = default;

bool Window::isOpen() const noexcept {
    return impl_ != nullptr && impl_->handle_ != nullptr &&
           !glfwWindowShouldClose(impl_->handle_);
}

void Window::pollEvents() {
    if (impl_ != nullptr && impl_->handle_ != nullptr) {
        impl_->resetTransient();
        glfwPollEvents();
        impl_->refreshContentScale();
    }
}

void Window::requestClose() {
    if (impl_ != nullptr && impl_->handle_ != nullptr) {
        glfwSetWindowShouldClose(impl_->handle_, GLFW_TRUE);
    }
}

void Window::show() {
    if (impl_ != nullptr && impl_->handle_ != nullptr) {
        glfwShowWindow(impl_->handle_);
    }
}

void Window::hide() {
    if (impl_ != nullptr && impl_->handle_ != nullptr) {
        glfwHideWindow(impl_->handle_);
    }
}

bool Window::visible() const noexcept {
    return impl_ != nullptr && impl_->handle_ != nullptr &&
           glfwGetWindowAttrib(impl_->handle_, GLFW_VISIBLE) == GLFW_TRUE;
}

void Window::setSize(uint32_t width, uint32_t height) {
    if (impl_ != nullptr && impl_->handle_ != nullptr && width > 0 &&
        height > 0) {
        glfwSetWindowSize(impl_->handle_, static_cast<int>(width),
                          static_cast<int>(height));
    }
}

void Window::setFullscreen(bool enabled) {
    if (impl_ == nullptr || impl_->handle_ == nullptr) {
        return;
    }
    const bool current = this->fullscreen();
    if (current == enabled) {
        return;
    }
    const bool was_visible = visible();
    if (enabled) {
        glfwGetWindowPos(impl_->handle_, &impl_->windowed_x_,
                         &impl_->windowed_y_);
        glfwGetWindowSize(impl_->handle_, &impl_->windowed_width_,
                          &impl_->windowed_height_);
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode =
            monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (monitor == nullptr || mode == nullptr) {
            return;
        }
        glfwSetWindowMonitor(impl_->handle_, monitor, 0, 0, mode->width,
                             mode->height, GLFW_DONT_CARE);
    } else {
        glfwSetWindowMonitor(impl_->handle_, nullptr, impl_->windowed_x_,
                             impl_->windowed_y_, impl_->windowed_width_,
                             impl_->windowed_height_, GLFW_DONT_CARE);
    }
    if (!was_visible) {
        glfwHideWindow(impl_->handle_);
    }
    impl_->refreshContentScale();
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(impl_->handle_, &width, &height);
    impl_->updateSize(width > 0 ? static_cast<uint32_t>(width) : 0u,
                      height > 0 ? static_cast<uint32_t>(height) : 0u);
}

bool Window::fullscreen() const noexcept {
    return impl_ != nullptr && impl_->handle_ != nullptr &&
           glfwGetWindowMonitor(impl_->handle_) != nullptr;
}

DpiScale Window::contentScale() const noexcept {
    return impl_ != nullptr ? impl_->content_scale_ : DpiScale{};
}

bool Window::minimized() const noexcept {
    return impl_ != nullptr && impl_->handle_ != nullptr &&
           glfwGetWindowAttrib(impl_->handle_, GLFW_ICONIFIED) == GLFW_TRUE;
}

uint32_t Window::width() const noexcept {
    return impl_ != nullptr ? impl_->width_ : 0;
}

uint32_t Window::windowWidth() const noexcept {
    if (impl_ == nullptr || impl_->handle_ == nullptr) {
        return width();
    }
    int value = 0;
    glfwGetWindowSize(impl_->handle_, &value, nullptr);
    return value > 0 ? static_cast<uint32_t>(value) : width();
}

uint32_t Window::windowHeight() const noexcept {
    if (impl_ == nullptr || impl_->handle_ == nullptr) {
        return height();
    }
    int value = 0;
    glfwGetWindowSize(impl_->handle_, nullptr, &value);
    return value > 0 ? static_cast<uint32_t>(value) : height();
}

uint32_t Window::height() const noexcept {
    return impl_ != nullptr ? impl_->height_ : 0;
}

const MouseState& Window::mouseState() const noexcept {
    static const MouseState empty{};
    return impl_ != nullptr ? impl_->mouse_ : empty;
}

std::span<const char32_t> Window::textInput() const noexcept {
    return impl_ != nullptr
               ? std::span<const char32_t>(impl_->text_input_)
               : std::span<const char32_t>{};
}

KeyState Window::keyState(Key key) const noexcept {
    static const KeyState empty{};
    const auto index = static_cast<size_t>(key);
    return impl_ != nullptr && index < impl_->keys_.size()
               ? impl_->keys_[index]
               : empty;
}

NativeWindowHandle Window::nativeHandle() const noexcept {
    return impl_ != nullptr ? static_cast<NativeWindowHandle>(impl_->handle_) : nullptr;
}

NativeWindowHandle Window::nativeWindowHandle() const noexcept {
#if defined(_WIN32)
    return impl_ != nullptr
               ? static_cast<NativeWindowHandle>(
                     glfwGetWin32Window(impl_->handle_))
               : nullptr;
#else
    return nativeHandle();
#endif
}

}  // namespace loom
