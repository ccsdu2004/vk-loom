#include <loom/policy/SyncPolicy.h>

#include <cassert>
#include <memory>

#include <loom/internal/ExternalSemaphore.h>

namespace loom {
namespace {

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

}  // namespace loom
