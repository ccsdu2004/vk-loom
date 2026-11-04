#pragma once

#include <string>
#include <utility>

namespace loom {

class Texture {
public:
    Texture() = default;

    explicit Texture(std::string name) : name_(std::move(name)) {}

    const std::string& name() const noexcept { return name_; }

    void* nativeView() const noexcept { return native_view_; }
    void setNativeView(void* view) noexcept { native_view_ = view; }

private:
    std::string name_;
    void*       native_view_ = nullptr;
};

}  // namespace loom
