#pragma once

#include <loom/Export.h>

#include <loom/ResourceHandle.h>

#include <functional>
#include <string>
#include <utility>

namespace loom {

// A reusable secondary command buffer. Recording may happen on any thread;
// execution must happen from a pass callback that is outside a render pass
// instance (for example a compute or transfer pass).
class LOOM_API RecordedCommands {
public:
    RecordedCommands() = default;

    explicit RecordedCommands(std::string name) : name_(std::move(name)) {}

    ~RecordedCommands() {
        if (destroy_) {
            destroy_();
        }
    }

    RecordedCommands(const RecordedCommands&) = delete;
    RecordedCommands& operator=(const RecordedCommands&) = delete;

    const std::string& name() const noexcept { return name_; }

    void* nativeHandle() const noexcept { return native_; }
    void setNativeHandle(void* native) noexcept { native_ = native; }

    void setDestroy(std::function<void()> destroy) {
        destroy_ = std::move(destroy);
    }

private:
    std::string           name_;
    void*                 native_ = nullptr;
    std::function<void()> destroy_;
};

}  // namespace loom
