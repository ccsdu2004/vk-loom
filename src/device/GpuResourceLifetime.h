#pragma once

#include <functional>
#include <utility>

namespace loom {

// Keeps GPU resources alive until both the owning wrapper and the renderer's
// outstanding frame work are done. Renderer-level services share this type.
struct GpuResourceLifetime {
    ~GpuResourceLifetime() { release(); }

    void release() noexcept {
        if (destroy) {
            std::function<void()> action = std::move(destroy);
            destroy = nullptr;
            action();
        }
    }

    std::function<void()> destroy;
};

}  // namespace loom
