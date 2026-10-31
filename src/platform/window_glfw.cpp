#include <loom/window.h>

#include <GLFW/glfw3.h>

#include <cstddef>
#include <mutex>
#include <utility>

namespace loom {
namespace {

std::mutex g_glfw_mutex;
std::size_t g_window_count = 0;

bool ensure_glfw() {
    std::lock_guard<std::mutex> lock(g_glfw_mutex);
    if (g_window_count == 0) {
        if (!glfwInit()) {
            return false;
        }
    }
    ++g_window_count;
    return true;
}

void release_glfw() {
    std::lock_guard<std::mutex> lock(g_glfw_mutex);
    if (g_window_count == 0) {
        return;
    }
    --g_window_count;
    if (g_window_count == 0) {
        glfwTerminate();
    }
}

Error platform_error(const char* fallback) {
    const char* description = nullptr;
    glfwGetError(&description);
    return Error{Error::Code::PlatformInitFailed,
                 description != nullptr ? description : fallback};
}

}  // namespace

Expected<Window, Error> Window::create(WindowDesc desc) {
    if (desc.width == 0 || desc.height == 0) {
        return Error{Error::Code::PlatformInitFailed, "window size must be non-zero"};
    }

    if (!ensure_glfw()) {
        return platform_error("glfwInit failed");
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, desc.resizable ? GLFW_TRUE : GLFW_FALSE);

    GLFWwindow* handle = glfwCreateWindow(static_cast<int>(desc.width),
                                          static_cast<int>(desc.height),
                                          desc.title.c_str(), nullptr, nullptr);
    if (handle == nullptr) {
        Error error = platform_error("glfwCreateWindow failed");
        release_glfw();
        return error;
    }

    int actual_width = 0;
    int actual_height = 0;
    glfwGetFramebufferSize(handle, &actual_width, &actual_height);
    if (actual_width <= 0 || actual_height <= 0) {
        glfwGetWindowSize(handle, &actual_width, &actual_height);
    }

    Window window(handle,
                  actual_width > 0 ? static_cast<uint32_t>(actual_width) : desc.width,
                  actual_height > 0 ? static_cast<uint32_t>(actual_height) : desc.height);

    glfwSetWindowUserPointer(handle, &window);
    glfwSetFramebufferSizeCallback(
        handle, [](GLFWwindow* glfw_window, int width, int height) {
            auto* window = static_cast<Window*>(glfwGetWindowUserPointer(glfw_window));
            if (window != nullptr) {
                window->update_size_impl(static_cast<uint32_t>(width),
                                         static_cast<uint32_t>(height));
            }
        });

    return window;
}

Window::Window(void* handle, uint32_t width, uint32_t height) noexcept
    : handle_(handle), width_(width), height_(height) {}

Window::~Window() {
    destroy();
}

Window::Window(Window&& other) noexcept
    : handle_(other.handle_), width_(other.width_), height_(other.height_) {
    other.handle_ = nullptr;
    other.width_ = 0;
    other.height_ = 0;

    if (handle_ != nullptr) {
        glfwSetWindowUserPointer(static_cast<GLFWwindow*>(handle_), this);
    }
}

Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        destroy();

        handle_ = other.handle_;
        width_ = other.width_;
        height_ = other.height_;

        other.handle_ = nullptr;
        other.width_ = 0;
        other.height_ = 0;

        if (handle_ != nullptr) {
            glfwSetWindowUserPointer(static_cast<GLFWwindow*>(handle_), this);
        }
    }
    return *this;
}

bool Window::is_open() const noexcept {
    return handle_ != nullptr && !glfwWindowShouldClose(static_cast<GLFWwindow*>(handle_));
}

void Window::poll_events() {
    if (handle_ != nullptr) {
        glfwPollEvents();
    }
}

uint32_t Window::width() const noexcept {
    return width_;
}

uint32_t Window::height() const noexcept {
    return height_;
}

NativeWindowHandle Window::native_handle() const noexcept {
    return handle_;
}

void Window::destroy() noexcept {
    if (handle_ == nullptr) {
        return;
    }

    auto* handle = static_cast<GLFWwindow*>(handle_);
    glfwSetWindowUserPointer(handle, nullptr);
    glfwDestroyWindow(handle);
    handle_ = nullptr;
    release_glfw();
}

void Window::update_size_impl(uint32_t width, uint32_t height) noexcept {
    width_ = width;
    height_ = height;
}

}  // namespace loom
