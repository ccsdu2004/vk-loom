#include <loom/window.h>

#include <GLFW/glfw3.h>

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

    impl->handle_ = glfwCreateWindow(static_cast<int>(desc.width),
                                     static_cast<int>(desc.height),
                                     desc.title.c_str(), nullptr, nullptr);
    if (impl->handle_ == nullptr) {
        Error error = platformError("glfwCreateWindow failed");
        releaseGlfw();
        return error;
    }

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
        glfwPollEvents();
    }
}

uint32_t Window::width() const noexcept {
    return impl_ != nullptr ? impl_->width_ : 0;
}

uint32_t Window::height() const noexcept {
    return impl_ != nullptr ? impl_->height_ : 0;
}

NativeWindowHandle Window::nativeHandle() const noexcept {
    return impl_ != nullptr ? static_cast<NativeWindowHandle>(impl_->handle_) : nullptr;
}

}  // namespace loom
