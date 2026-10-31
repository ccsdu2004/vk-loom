#pragma once

#include <loom/Error.h>
#include <loom/EscapeHatch.h>

#include <cstdint>

namespace loom {

class ExternalSemaphore;

// Per-frame sync token owned by the policy. Valid until destroyFrameSync().
struct FrameSync {
    uint32_t frame_index = 0;
    uint64_t timeline_value = 0;
    NativeSemaphoreHandle signal_semaphore = nullptr;
    NativeSemaphoreHandle wait_semaphore = nullptr;
};

// Value/semaphore handed back by submitAndSignal() for the caller to wait on.
struct FrameSignal {
    uint64_t timeline_value = 0;
    NativeSemaphoreHandle semaphore = nullptr;
};

class SyncPolicy {
public:
    virtual ~SyncPolicy() = default;

    virtual const char* name() const noexcept = 0;

    // Returned token stays valid until destroyFrameSync().
    virtual Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) = 0;
    virtual void destroyFrameSync(FrameSync& frame_sync) noexcept = 0;

    // Must be called after the frame has been submitted to the GPU.
    virtual Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) = 0;
    virtual void waitForFrame(const FrameSync& frame_sync) = 0;

    virtual bool supportsTimeline() const noexcept = 0;
    virtual bool supportsExternalInjection() const noexcept = 0;
};

// Borrows an externally owned semaphore. Pair with ManualLifetimePolicy.
class ExternalSyncPolicy final : public SyncPolicy {
public:
    explicit ExternalSyncPolicy(ExternalSemaphore& semaphore) noexcept;

    const char* name() const noexcept override;

    Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) override;
    void destroyFrameSync(FrameSync& frame_sync) noexcept override;
    Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) override;
    void waitForFrame(const FrameSync& frame_sync) override;

    bool supportsTimeline() const noexcept override;
    bool supportsExternalInjection() const noexcept override;

private:
    ExternalSemaphore& semaphore_;
};

}  // namespace loom
