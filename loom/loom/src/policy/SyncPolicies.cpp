#include <loom/policy/SyncPolicy.h>

#include <cassert>
#include <memory>
#include <vector>

#include <loom/ExternalSemaphore.h>

#include "SyncPoliciesInternal.h"

#include "device/VulkanContext.h"

#include <limits>

namespace loom {
namespace {

// Upper bound for waiting on a frame. A GPU hang or device loss surfaces as an
// error after this instead of blocking forever.
constexpr uint64_t kFrameWaitTimeoutNs = 5000000000ull;

class TimelineSyncPolicy final : public SyncPolicy,
                                  public loom::detail::VulkanSyncPolicy {
public:
    ~TimelineSyncPolicy() override;

    const char* name() const noexcept override;
    Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) override;
    void destroyFrameSync(FrameSync& frame_sync) noexcept override;
    Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) override;
    Expected<void, Error> waitForFrame(const FrameSync& frame_sync) override;
    bool supportsTimeline() const noexcept override;
    bool supportsExternalInjection() const noexcept override;

    bool initialize(VkDevice device, uint32_t frame_count) override;
    bool ready() const noexcept override;

private:
    VkDevice      device_ = VK_NULL_HANDLE;
    VkSemaphore   timeline_ = VK_NULL_HANDLE;
    uint64_t      next_timeline_value_ = 1;
};

// CPU fence-array placeholder. The Vulkan-backed implementation will track one
// fence per frame slot.
class FenceArraySyncPolicy final : public SyncPolicy,
                                   public loom::detail::VulkanSyncPolicy {
public:
    ~FenceArraySyncPolicy() override;

    const char* name() const noexcept override;
    Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) override;
    void destroyFrameSync(FrameSync& frame_sync) noexcept override;
    Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) override;
    Expected<void, Error> waitForFrame(const FrameSync& frame_sync) override;
    bool supportsTimeline() const noexcept override;
    bool supportsExternalInjection() const noexcept override;

    bool initialize(VkDevice device, uint32_t frame_count) override;
    bool ready() const noexcept override;
    VkFence fenceForSlot(uint32_t slot) const noexcept override;
    void recoverSlot(uint32_t slot) noexcept override;

private:
    VkDevice               device_ = VK_NULL_HANDLE;
    std::vector<VkFence>   fences_;
    uint64_t               next_timeline_value_ = 1;
};

class ExternalSyncPolicy final : public SyncPolicy {
public:
    explicit ExternalSyncPolicy(ExternalSemaphore& semaphore) noexcept;

    const char* name() const noexcept override;

    Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) override;
    void destroyFrameSync(FrameSync& frame_sync) noexcept override;
    Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) override;
    Expected<void, Error> waitForFrame(const FrameSync& frame_sync) override;

    bool supportsTimeline() const noexcept override;
    bool supportsExternalInjection() const noexcept override;

private:
    ExternalSemaphore& semaphore_;
};

TimelineSyncPolicy::~TimelineSyncPolicy() {
    if (timeline_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, timeline_, nullptr);
    }
}

const char* TimelineSyncPolicy::name() const noexcept {
    return "TimelineSyncPolicy";
}

bool TimelineSyncPolicy::initialize(VkDevice device, uint32_t frame_count) {
    (void)frame_count;
    if (timeline_ != VK_NULL_HANDLE) {
        return true;
    }
    if (device == VK_NULL_HANDLE) {
        return false;
    }

    VkSemaphoreTypeCreateInfo type_info{};
    type_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    type_info.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    type_info.initialValue = 0;

    VkSemaphoreCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    create_info.pNext = &type_info;

    if (vkCreateSemaphore(device, &create_info, nullptr, &timeline_) !=
        VK_SUCCESS) {
        timeline_ = VK_NULL_HANDLE;
        return false;
    }
    device_ = device;
    return true;
}

bool TimelineSyncPolicy::ready() const noexcept {
    return timeline_ != VK_NULL_HANDLE;
}

Expected<FrameSync, Error> TimelineSyncPolicy::createFrameSync(
    uint32_t frame_index) {
    FrameSync frame_sync;
    frame_sync.frame_index = frame_index;
    frame_sync.timeline_value = next_timeline_value_++;
    frame_sync.signal_semaphore =
        reinterpret_cast<NativeSemaphoreHandle>(timeline_);
    return frame_sync;
}

void TimelineSyncPolicy::destroyFrameSync(FrameSync& frame_sync) noexcept {
    frame_sync = {};
}

Expected<FrameSignal, Error> TimelineSyncPolicy::submitAndSignal(
    FrameSync& frame_sync) {
    FrameSignal signal;
    signal.timeline_value = frame_sync.timeline_value;
    signal.semaphore = frame_sync.signal_semaphore;
    return signal;
}

Expected<void, Error> TimelineSyncPolicy::waitForFrame(
    const FrameSync& frame_sync) {
    if (timeline_ == VK_NULL_HANDLE || device_ == VK_NULL_HANDLE ||
        frame_sync.timeline_value == 0) {
        return {};
    }

    VkSemaphoreWaitInfo wait_info{};
    wait_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    wait_info.semaphoreCount = 1;
    wait_info.pSemaphores = &timeline_;
    wait_info.pValues = &frame_sync.timeline_value;
    const VkResult result =
        vkWaitSemaphores(device_, &wait_info, kFrameWaitTimeoutNs);
    if (result == VK_TIMEOUT) {
        return Error{Error::Code::VulkanCreationFailed,
                     "TimelineSyncPolicy::waitForFrame: timed out waiting for "
                     "the frame (GPU hang?)"};
    }
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "TimelineSyncPolicy::waitForFrame: vkWaitSemaphores "
                     "failed"};
    }
    return {};
}

bool TimelineSyncPolicy::supportsTimeline() const noexcept {
    return true;
}

bool TimelineSyncPolicy::supportsExternalInjection() const noexcept {
    return false;
}

FenceArraySyncPolicy::~FenceArraySyncPolicy() {
    if (device_ != VK_NULL_HANDLE) {
        for (VkFence fence : fences_) {
            if (fence != VK_NULL_HANDLE) {
                vkDestroyFence(device_, fence, nullptr);
            }
        }
    }
    fences_.clear();
}

const char* FenceArraySyncPolicy::name() const noexcept {
    return "FenceArraySyncPolicy";
}

bool FenceArraySyncPolicy::initialize(VkDevice device,
                                      uint32_t frame_count) {
    if (!fences_.empty()) {
        return true;
    }
    if (device == VK_NULL_HANDLE || frame_count == 0) {
        return false;
    }

    VkFenceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    create_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    fences_.resize(frame_count, VK_NULL_HANDLE);
    for (uint32_t index = 0; index < frame_count; ++index) {
        if (vkCreateFence(device, &create_info, nullptr, &fences_[index]) !=
            VK_SUCCESS) {
            for (VkFence fence : fences_) {
                if (fence != VK_NULL_HANDLE) {
                    vkDestroyFence(device, fence, nullptr);
                }
            }
            fences_.clear();
            return false;
        }
    }
    device_ = device;
    return true;
}

bool FenceArraySyncPolicy::ready() const noexcept {
    return device_ != VK_NULL_HANDLE && !fences_.empty();
}

VkFence FenceArraySyncPolicy::fenceForSlot(uint32_t slot) const noexcept {
    if (slot >= fences_.size()) {
        return VK_NULL_HANDLE;
    }
    return fences_[slot];
}

void FenceArraySyncPolicy::recoverSlot(uint32_t slot) noexcept {
    if (device_ == VK_NULL_HANDLE || slot >= fences_.size()) {
        return;
    }

    if (fences_[slot] != VK_NULL_HANDLE) {
        vkDestroyFence(device_, fences_[slot], nullptr);
        fences_[slot] = VK_NULL_HANDLE;
    }

    VkFenceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    create_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    (void)vkCreateFence(device_, &create_info, nullptr, &fences_[slot]);
}

Expected<FrameSync, Error> FenceArraySyncPolicy::createFrameSync(
    uint32_t frame_index) {
    FrameSync frame_sync;
    frame_sync.frame_index = frame_index;
    frame_sync.timeline_value = next_timeline_value_++;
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

Expected<void, Error> FenceArraySyncPolicy::waitForFrame(
    const FrameSync& frame_sync) {
    if (device_ == VK_NULL_HANDLE ||
        frame_sync.frame_index >= fences_.size()) {
        return {};
    }
    VkFence fence = fences_[frame_sync.frame_index];
    if (fence == VK_NULL_HANDLE) {
        return {};
    }
    const VkResult result =
        vkWaitForFences(device_, 1, &fence, VK_TRUE, kFrameWaitTimeoutNs);
    if (result == VK_TIMEOUT) {
        return Error{Error::Code::VulkanCreationFailed,
                     "FenceArraySyncPolicy::waitForFrame: timed out waiting "
                     "for the frame (GPU hang?)"};
    }
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "FenceArraySyncPolicy::waitForFrame: vkWaitForFences "
                     "failed"};
    }
    return {};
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

Expected<void, Error> ExternalSyncPolicy::waitForFrame(
    const FrameSync& frame_sync) {
    // The external owner is responsible for waiting on its own semaphore.
    (void)frame_sync;
    return {};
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

namespace detail {

VulkanSyncPolicy* asVulkanSyncPolicy(SyncPolicy& policy) noexcept {
    return dynamic_cast<VulkanSyncPolicy*>(&policy);
}

}  // namespace detail

namespace detail {

void VulkanSyncPolicy::attachPolicyServices(const PolicyServices& services) {
    if (services.context != nullptr) {
        (void)initialize(services.context->device(),
                         VulkanContext::kMaxFramesInFlight);
    }
}

void VulkanSyncPolicy::detachPolicyServices() noexcept {}

}  // namespace detail

}  // namespace loom
