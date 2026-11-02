#include <loom/policy/SyncPolicy.h>

#include <cassert>
#include <memory>

#include <loom/internal/ExternalSemaphore.h>

namespace loom {
namespace {

// CPU timeline placeholder. The Vulkan-backed implementation will allocate and
// signal a real timeline semaphore when the device layer lands.
class TimelineSyncPolicy final : public SyncPolicy {
public:
    const char* name() const noexcept override;
    Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) override;
    void destroyFrameSync(FrameSync& frame_sync) noexcept override;
    Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) override;
    void waitForFrame(const FrameSync& frame_sync) override;
    bool supportsTimeline() const noexcept override;
    bool supportsExternalInjection() const noexcept override;

private:
    uint64_t next_timeline_value_ = 1;
};

// CPU fence-array placeholder. The Vulkan-backed implementation will track one
// fence per frame slot.
class FenceArraySyncPolicy final : public SyncPolicy {
public:
    const char* name() const noexcept override;
    Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) override;
    void destroyFrameSync(FrameSync& frame_sync) noexcept override;
    Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) override;
    void waitForFrame(const FrameSync& frame_sync) override;
    bool supportsTimeline() const noexcept override;
    bool supportsExternalInjection() const noexcept override;
};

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

const char* TimelineSyncPolicy::name() const noexcept {
    return "TimelineSyncPolicy";
}

Expected<FrameSync, Error> TimelineSyncPolicy::createFrameSync(
    uint32_t frame_index) {
    FrameSync frame_sync;
    frame_sync.frame_index = frame_index;
    frame_sync.timeline_value = next_timeline_value_++;
    return frame_sync;
}

void TimelineSyncPolicy::destroyFrameSync(FrameSync& frame_sync) noexcept {
    frame_sync = {};
}

Expected<FrameSignal, Error> TimelineSyncPolicy::submitAndSignal(
    FrameSync& frame_sync) {
    FrameSignal signal;
    signal.timeline_value = frame_sync.timeline_value;
    return signal;
}

void TimelineSyncPolicy::waitForFrame(const FrameSync& frame_sync) {
    (void)frame_sync;
}

bool TimelineSyncPolicy::supportsTimeline() const noexcept {
    return true;
}

bool TimelineSyncPolicy::supportsExternalInjection() const noexcept {
    return false;
}

const char* FenceArraySyncPolicy::name() const noexcept {
    return "FenceArraySyncPolicy";
}

Expected<FrameSync, Error> FenceArraySyncPolicy::createFrameSync(
    uint32_t frame_index) {
    FrameSync frame_sync;
    frame_sync.frame_index = frame_index;
    frame_sync.timeline_value = static_cast<uint64_t>(frame_index) + 1;
    return frame_sync;
}

void FenceArraySyncPolicy::destroyFrameSync(FrameSync& frame_sync) noexcept {
    frame_sync = {};
}

Expected<FrameSignal, Error> FenceArraySyncPolicy::submitAndSignal(
    FrameSync& frame_sync) {
    FrameSignal signal;
    signal.timeline_value = frame_sync.timeline_value;
    return signal;
}

void FenceArraySyncPolicy::waitForFrame(const FrameSync& frame_sync) {
    (void)frame_sync;
}

bool FenceArraySyncPolicy::supportsTimeline() const noexcept {
    return false;
}

bool FenceArraySyncPolicy::supportsExternalInjection() const noexcept {
    return false;
}

ExternalSyncPolicy::ExternalSyncPolicy(ExternalSemaphore& semaphore) noexcept
    : semaphore_(semaphore) {
    assert(semaphore_.handle() != nullptr &&
           "ExternalSyncPolicy requires a live ExternalSemaphore");
}

const char* ExternalSyncPolicy::name() const noexcept {
    return "ExternalSyncPolicy";
}

Expected<FrameSync, Error> ExternalSyncPolicy::createFrameSync(
    uint32_t frame_index) {
    NativeSemaphoreHandle handle = semaphore_.handle();
    if (handle == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "ExternalSyncPolicy::createFrameSync: external semaphore "
                     "has been destroyed"};
    }

    FrameSync frame_sync;
    frame_sync.frame_index = frame_index;
    frame_sync.signal_semaphore = handle;
    return frame_sync;
}

void ExternalSyncPolicy::destroyFrameSync(FrameSync& frame_sync) noexcept {
    frame_sync.signal_semaphore = nullptr;
    frame_sync.wait_semaphore = nullptr;
    frame_sync.timeline_value = 0;
}

Expected<FrameSignal, Error> ExternalSyncPolicy::submitAndSignal(
    FrameSync& frame_sync) {
    if (frame_sync.signal_semaphore == nullptr || semaphore_.handle() == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "ExternalSyncPolicy::submitAndSignal: external semaphore "
                     "is no longer available"};
    }

    semaphore_.notifyFrameSubmitted(frame_sync.timeline_value);

    FrameSignal signal;
    signal.timeline_value = frame_sync.timeline_value;
    signal.semaphore = frame_sync.signal_semaphore;
    return signal;
}

void ExternalSyncPolicy::waitForFrame(const FrameSync& frame_sync) {
    // The external owner is responsible for waiting on its own semaphore.
    (void)frame_sync;
}

bool ExternalSyncPolicy::supportsTimeline() const noexcept {
    return false;
}

bool ExternalSyncPolicy::supportsExternalInjection() const noexcept {
    return true;
}

}  // namespace

std::unique_ptr<SyncPolicy> createExternalSyncPolicy(
    ExternalSemaphore& semaphore) {
    return std::make_unique<ExternalSyncPolicy>(semaphore);
}

std::unique_ptr<SyncPolicy> createTimelineSyncPolicy() {
    return std::make_unique<TimelineSyncPolicy>();
}

std::unique_ptr<SyncPolicy> createFenceArraySyncPolicy() {
    return std::make_unique<FenceArraySyncPolicy>();
}

}  // namespace loom
