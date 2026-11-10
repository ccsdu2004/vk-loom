#pragma once

#include <functional>
#include <string>
#include <utility>

namespace loom {

class Texture {
public:
    Texture() = default;

    explicit Texture(std::string name) : name_(std::move(name)) {}

    ~Texture() {
        if (destroy_) {
            destroy_();
        }
    }

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    const std::string& name() const noexcept { return name_; }

    void* nativeView() const noexcept { return native_view_; }
    void setNativeView(void* view) noexcept { native_view_ = view; }

    void setDestroy(std::function<void()> destroy) {
        destroy_ = std::move(destroy);
    }

private:
    std::string          name_;
    void*                native_view_ = nullptr;
    std::function<void()> destroy_;
};

}  // namespace loom
