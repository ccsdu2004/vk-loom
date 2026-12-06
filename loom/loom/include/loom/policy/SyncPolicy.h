#pragma once

#include <loom/Export.h>

#include <loom/Error.h>
#include <loom/EscapeHatch.h>
#include <loom/Predef.h>

#include <cstdint>
#include <memory>

namespace loom {

// Per-frame sync token owned by the policy. Valid until destroyFrameSync().
struct LOOM_API FrameSync {
    uint32_t frame_index = 0;
    uint64_t timeline_value = 0;
    NativeSemaphoreHandle signal_semaphore = nullptr;
    NativeSemaphoreHandle wait_semaphore = nullptr;
};

// Value/semaphore handed back by submitAndSignal() for the caller to wait on.
struct LOOM_API FrameSignal {
    uint64_t timeline_value = 0;
    NativeSemaphoreHandle semaphore = nullptr;
};

class LOOM_API SyncPolicy {
public:
    virtual ~SyncPolicy() = default;

    virtual const char* name() const noexcept = 0;

    // Returned token stays valid until destroyFrameSync().
    virtual Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) = 0;
    virtual void destroyFrameSync(FrameSync& frame_sync) noexcept = 0;

    // Must be called after the frame has been submitted to the GPU. Returns an
    // error on timeout (device hang) or device loss instead of blocking forever.
    virtual Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) = 0;
    virtual Expected<void, Error> waitForFrame(const FrameSync& frame_sync) = 0;

    virtual bool supportsTimeline() const noexcept = 0;
    virtual bool supportsExternalInjection() const noexcept = 0;
};

// Borrows an externally owned semaphore. Pair with ManualLifetimePolicy.
LOOM_API std::unique_ptr<SyncPolicy> createExternalSyncPolicy(
    ExternalSemaphore& semaphore);

// Placeholder implementations until the Vulkan device layer exists.
LOOM_API std::unique_ptr<SyncPolicy> createTimelineSyncPolicy();
LOOM_API std::unique_ptr<SyncPolicy> createFenceArraySyncPolicy();

}  // namespace loom
