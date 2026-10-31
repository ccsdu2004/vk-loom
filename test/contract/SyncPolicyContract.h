#pragma once

#include "TestFramework.h"

#include <loom/internal/ExternalSemaphore.h>
#include <loom/policy/SyncPolicy.h>

#include <cstdint>
#include <memory>

namespace {

class FakeSyncPolicy final : public loom::SyncPolicy {
public:
    const char* name() const noexcept override { return "FakeSyncPolicy"; }

    loom::Expected<loom::FrameSync, loom::Error> createFrameSync(
        uint32_t frame_index) override {
        ++create_calls;
        loom::FrameSync frame_sync;
        frame_sync.frame_index = frame_index;
        frame_sync.timeline_value = ++next_timeline;
        frame_sync.signal_semaphore = &signal_token_;
        return frame_sync;
    }

    void destroyFrameSync(loom::FrameSync& frame_sync) noexcept override {
        ++destroy_calls;
        frame_sync = {};
    }

    loom::Expected<loom::FrameSignal, loom::Error> submitAndSignal(
        loom::FrameSync& frame_sync) override {
        submitted = true;
        last_signal.timeline_value = frame_sync.timeline_value;
        last_signal.semaphore = frame_sync.signal_semaphore;
        return last_signal;
    }

    void waitForFrame(const loom::FrameSync& frame_sync) override {
        ++wait_calls;
        waited_after_submit =
            submitted && frame_sync.timeline_value == last_signal.timeline_value;
    }

    bool supportsTimeline() const noexcept override { return true; }
    bool supportsExternalInjection() const noexcept override { return false; }

    int create_calls = 0;
    int destroy_calls = 0;
    int wait_calls = 0;
    bool submitted = false;
    bool waited_after_submit = false;
    uint64_t next_timeline = 0;
    loom::FrameSignal last_signal;
    int signal_token_ = 0;
};

template <typename T>
concept HasDeletionQueue = requires(T& value) { value.deletionQueue(); };

template <typename T>
concept HasSubmitPolicy = requires(T& value) { value.submitPolicy(); };

}  // namespace

LOOM_TEST(CreateFrameSyncReturnsValidToken) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(2);
    LOOM_CHECK(created);
    LOOM_CHECK(created->frame_index == 2);
    LOOM_CHECK(created->timeline_value != 0);
    LOOM_CHECK(created->signal_semaphore != nullptr);
    LOOM_CHECK(policy.create_calls == 1);
    LOOM_CHECK(policy.name() != nullptr);
}

LOOM_TEST(SubmitAndSignalReturnsWaitableValue) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(0);
    LOOM_CHECK(created);

    auto signal = policy.submitAndSignal(*created);
    LOOM_CHECK(signal);
    LOOM_CHECK(signal->timeline_value == created->timeline_value);
    LOOM_CHECK(signal->semaphore == created->signal_semaphore);
    LOOM_CHECK(policy.supportsTimeline());
    LOOM_CHECK(!policy.supportsExternalInjection());
}

LOOM_TEST(DestroyFrameSyncClearsToken) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(1);
    LOOM_CHECK(created);

    policy.destroyFrameSync(*created);
    LOOM_CHECK(created->frame_index == 0);
    LOOM_CHECK(created->timeline_value == 0);
    LOOM_CHECK(created->signal_semaphore == nullptr);
    LOOM_CHECK(policy.destroy_calls == 1);
}

LOOM_TEST(WaitForFrameAfterSubmit) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(0);
    LOOM_CHECK(created);

    auto signal = policy.submitAndSignal(*created);
    LOOM_CHECK(signal);
    policy.waitForFrame(*created);
    LOOM_CHECK(policy.wait_calls == 1);
    LOOM_CHECK(policy.waited_after_submit);
}

LOOM_TEST(PolicyExposesOnlySyncSurface) {
    static_assert(!HasDeletionQueue<loom::SyncPolicy>);
    static_assert(!HasSubmitPolicy<loom::SyncPolicy>);
    LOOM_CHECK(true);
}

LOOM_TEST(ExternalSyncPolicyBorrowsSemaphore) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    LOOM_CHECK(created);

    auto policy = std::make_unique<loom::ExternalSyncPolicy>(*created);
    LOOM_CHECK(policy->supportsExternalInjection());
    LOOM_CHECK(!policy->supportsTimeline());

    auto frame_sync = policy->createFrameSync(0);
    LOOM_CHECK(frame_sync);
    LOOM_CHECK(frame_sync->frame_index == 0);
    LOOM_CHECK(frame_sync->signal_semaphore == &native);

    created->notifyDestroyed();
    LOOM_CHECK(created->handle() == nullptr);

    auto rejected = policy->createFrameSync(1);
    LOOM_CHECK(!rejected);
    LOOM_CHECK(rejected.error().code == loom::Error::Code::VulkanCreationFailed);

    policy.reset();
    LOOM_CHECK(created->handle() == nullptr);
}

LOOM_TEST(ExternalSyncPolicyDoesNotDestroySemaphore) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    LOOM_CHECK(created);

    {
        loom::ExternalSyncPolicy policy(*created);
        auto frame_sync = policy.createFrameSync(0);
        LOOM_CHECK(frame_sync);
        policy.destroyFrameSync(*frame_sync);
    }

    LOOM_CHECK(created->handle() == &native);
}

LOOM_TEST(ExternalSubmitNotifiesCallback) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    LOOM_CHECK(created);

    loom::ExternalSyncPolicy policy(*created);
    auto frame_sync = policy.createFrameSync(3);
    LOOM_CHECK(frame_sync);
    frame_sync->timeline_value = 42;

    uint64_t seen = 0;
    created->onFrameSubmitted([&seen](uint64_t value) { seen = value; });

    auto signal = policy.submitAndSignal(*frame_sync);
    LOOM_CHECK(signal);
    LOOM_CHECK(signal->semaphore == &native);
    LOOM_CHECK(seen == 42);
}
