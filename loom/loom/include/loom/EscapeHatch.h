#pragma once

#include <loom/Export.h>

namespace loom {

using NativeCommandBuffer   = void*;
using NativeDevice          = void*;
using NativeSemaphoreHandle = void*;

class LOOM_API EscapeHatch {
public:
    EscapeHatch() noexcept = default;
    EscapeHatch(NativeCommandBuffer command_buffer, NativeDevice device) noexcept
        : command_buffer_(command_buffer), device_(device) {}

    NativeCommandBuffer command_buffer() const noexcept { return command_buffer_; }
    NativeDevice device() const noexcept { return device_; }

private:
    NativeCommandBuffer command_buffer_ = nullptr;
    NativeDevice        device_ = nullptr;
};

}  // namespace loom
