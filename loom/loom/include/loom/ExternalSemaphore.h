#pragma once

#include <loom/Export.h>

#include <loom/Error.h>
#include <loom/EscapeHatch.h>

#include <cstdint>
#include <functional>
#include <memory>

namespace loom {

// Fifth ownership role: an externally owned native semaphore that the
// framework cooperates with but never destroys.
class LOOM_API ExternalSemaphore {
public:
    static Expected<ExternalSemaphore, Error> create(NativeSemaphoreHandle handle);

    ~ExternalSemaphore();

    ExternalSemaphore(ExternalSemaphore&&) noexcept;
    ExternalSemaphore& operator=(ExternalSemaphore&&) noexcept;

    ExternalSemaphore(const ExternalSemaphore&) = delete;
    ExternalSemaphore& operator=(const ExternalSemaphore&) = delete;

    NativeSemaphoreHandle handle() const noexcept;

    // Replaces any previously registered callback.
    void onFrameSubmitted(std::function<void(uint64_t)> callback);

    // Framework hook: calls the registered callback with this frame's timeline
    // value. Does nothing after notifyDestroyed().
    void notifyFrameSubmitted(uint64_t timeline_value);

    // The owner calls this before destroying the native semaphore.
    void notifyDestroyed();

private:
    struct Impl;

    explicit ExternalSemaphore(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
