#pragma once

#include <gtest/gtest.h>

#include <loom/ExternalSemaphore.h>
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

    loom::Expected<void, loom::Error> waitForFrame(
        const loom::FrameSync& frame_sync) override {
        ++wait_calls;
        waited_after_submit =
            submitted && frame_sync.timeline_value == last_signal.timeline_value;
        return {};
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

TEST(SyncPolicy, CreateFrameSyncReturnsValidToken) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(2);
    ASSERT_TRUE(created);
    ASSERT_TRUE(created->frame_index == 2);
    ASSERT_TRUE(created->timeline_value != 0);
    ASSERT_TRUE(created->signal_semaphore != nullptr);
    ASSERT_TRUE(policy.create_calls == 1);
    ASSERT_TRUE(policy.name() != nullptr);
}

TEST(SyncPolicy, SubmitAndSignalReturnsWaitableValue) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(0);
    ASSERT_TRUE(created);

    auto signal = policy.submitAndSignal(*created);
    ASSERT_TRUE(signal);
    ASSERT_TRUE(signal->timeline_value == created->timeline_value);
    ASSERT_TRUE(signal->semaphore == created->signal_semaphore);
    ASSERT_TRUE(policy.supportsTimeline());
    ASSERT_TRUE(!policy.supportsExternalInjection());
}

TEST(SyncPolicy, DestroyFrameSyncClearsToken) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(1);
    ASSERT_TRUE(created);

    policy.destroyFrameSync(*created);
    ASSERT_TRUE(created->frame_index == 0);
    ASSERT_TRUE(created->timeline_value == 0);
    ASSERT_TRUE(created->signal_semaphore == nullptr);
    ASSERT_TRUE(policy.destroy_calls == 1);
}

TEST(SyncPolicy, WaitForFrameAfterSubmit) {
    FakeSyncPolicy policy;
    auto created = policy.createFrameSync(0);
    ASSERT_TRUE(created);

    auto signal = policy.submitAndSignal(*created);
    ASSERT_TRUE(signal);
    policy.waitForFrame(*created);
    ASSERT_TRUE(policy.wait_calls == 1);
    ASSERT_TRUE(policy.waited_after_submit);
}

TEST(SyncPolicy, PolicyExposesOnlySyncSurface) {
    static_assert(!HasDeletionQueue<loom::SyncPolicy>);
    static_assert(!HasSubmitPolicy<loom::SyncPolicy>);
    ASSERT_TRUE(true);
}

TEST(SyncPolicy, ExternalSyncPolicyBorrowsSemaphore) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);

    auto policy = loom::createExternalSyncPolicy(*created);
    ASSERT_TRUE(policy);
    ASSERT_TRUE(policy->supportsExternalInjection());
    ASSERT_TRUE(!policy->supportsTimeline());

    auto frame_sync = policy->createFrameSync(0);
    ASSERT_TRUE(frame_sync);
    ASSERT_TRUE(frame_sync->frame_index == 0);
    ASSERT_TRUE(frame_sync->signal_semaphore == &native);

    created->notifyDestroyed();
    ASSERT_TRUE(created->handle() == nullptr);

    auto rejected = policy->createFrameSync(1);
    ASSERT_TRUE(!rejected);
    ASSERT_TRUE(rejected.error().code == loom::Error::Code::VulkanCreationFailed);

    policy.reset();
    ASSERT_TRUE(created->handle() == nullptr);
}

TEST(SyncPolicy, ExternalSyncPolicyDoesNotDestroySemaphore) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);

    {
        auto policy_ptr = loom::createExternalSyncPolicy(*created);
        ASSERT_TRUE(policy_ptr);
        loom::SyncPolicy& policy = *policy_ptr;

        auto frame_sync = policy.createFrameSync(0);
        ASSERT_TRUE(frame_sync);
        policy.destroyFrameSync(*frame_sync);
    }

    ASSERT_TRUE(created->handle() == &native);
}

TEST(SyncPolicy, ExternalSubmitNotifiesCallback) {
    int native = 0;
    auto created = loom::ExternalSemaphore::create(&native);
    ASSERT_TRUE(created);

    auto policy_ptr = loom::createExternalSyncPolicy(*created);
    ASSERT_TRUE(policy_ptr);
    loom::SyncPolicy& policy = *policy_ptr;
    auto frame_sync = policy.createFrameSync(3);
    ASSERT_TRUE(frame_sync);
    frame_sync->timeline_value = 42;

    uint64_t seen = 0;
    created->onFrameSubmitted([&seen](uint64_t value) { seen = value; });

    auto signal = policy.submitAndSignal(*frame_sync);
    ASSERT_TRUE(signal);
    ASSERT_TRUE(signal->semaphore == &native);
    ASSERT_TRUE(seen == 42);
}
