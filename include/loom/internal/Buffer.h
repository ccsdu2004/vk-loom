#pragma once

#include <string>
#include <utility>

namespace loom {

class Buffer {
public:
    Buffer() = default;

    explicit Buffer(std::string name, void* native = nullptr)
        : name_(std::move(name)), native_(native) {}

    const std::string& name() const noexcept { return name_; }
    void* nativeHandle() const noexcept { return native_; }

private:
    std::string name_;
    void*       native_ = nullptr;
};

}  // namespace loom
