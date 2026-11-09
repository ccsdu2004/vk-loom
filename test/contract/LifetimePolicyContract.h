#pragma once

#include <gtest/gtest.h>

#include <loom/DeletionQueue.h>
#include <loom/policy/LifetimePolicy.h>

#include <cstdint>
#include <string_view>

namespace {

template <typename T>
concept HasTimelineQuery = requires(const T& value) { value.supportsTimeline(); };

template <typename T>
concept HasSyncPolicyAccess = requires(T& value) { value.syncPolicy(); };

}  // namespace

TEST(LifetimePolicy, AcquireReturnsLiveToken) {
    auto policy_ptr = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;
    auto token = policy.acquire();
    ASSERT_TRUE(token);
    ASSERT_TRUE(*token != loom::kInvalidLifetimeToken);
    ASSERT_TRUE(std::string_view(policy.name()) == "AutoLifetimePolicy");
}

TEST(LifetimePolicy, AcquireReturnsUniqueTokens) {
    auto policy_ptr = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;
    auto first = policy.acquire();
    auto second = policy.acquire();
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(*first != *second);
    ASSERT_TRUE(policy.name() != nullptr);
}

TEST(LifetimePolicy, RetireSchedulesDeletion) {
    loom::DeletionQueue queue;
    queue.setCurrentRetireValue(5);

    auto policy_ptr = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;
    auto token = policy.acquire();
    ASSERT_TRUE(token);

    int destroyed = 0;
    auto retired = policy.retire(*token, queue, [&destroyed] { ++destroyed; });
    ASSERT_TRUE(retired);
    ASSERT_TRUE(queue.size() == 1);
    ASSERT_TRUE(destroyed == 0);

    policy.collectGarbage(queue, 4);
    ASSERT_TRUE(destroyed == 0);
    ASSERT_TRUE(queue.size() == 1);

    policy.collectGarbage(queue, 5);
    ASSERT_TRUE(destroyed == 1);
    ASSERT_TRUE(queue.size() == 0);
}

TEST(LifetimePolicy, RetireUnknownTokenFails) {
    loom::DeletionQueue queue;
    auto policy_ptr = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;

    auto retired = policy.retire(999, queue, [] {});
    ASSERT_TRUE(!retired);
    ASSERT_TRUE(retired.error().code == loom::Error::Code::InvalidLifetimeToken);
    ASSERT_TRUE(queue.size() == 0);
}

TEST(LifetimePolicy, RetireTwiceFails) {
    loom::DeletionQueue queue;
    auto policy_ptr = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;

    auto token = policy.acquire();
    ASSERT_TRUE(token);
    ASSERT_TRUE(policy.retire(*token, queue, [] {}));

    auto retired_again = policy.retire(*token, queue, [] {});
    ASSERT_TRUE(!retired_again);
    ASSERT_TRUE(retired_again.error().code ==
               loom::Error::Code::InvalidLifetimeToken);
}

TEST(LifetimePolicy, CollectGarbageRespectsTimeline) {
    loom::DeletionQueue queue;
    auto policy_ptr = loom::createAutoLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;

    queue.setCurrentRetireValue(5);
    auto early = policy.acquire();
    ASSERT_TRUE(early);
    int destroyed = 0;
    ASSERT_TRUE(policy.retire(*early, queue, [&destroyed] { ++destroyed; }));

    queue.setCurrentRetireValue(10);
    auto late = policy.acquire();
    ASSERT_TRUE(late);
    ASSERT_TRUE(policy.retire(*late, queue, [&destroyed] { ++destroyed; }));

    policy.collectGarbage(queue, 9);
    ASSERT_TRUE(destroyed == 1);
    ASSERT_TRUE(queue.size() == 1);

    policy.collectGarbage(queue, 10);
    ASSERT_TRUE(destroyed == 2);
    ASSERT_TRUE(queue.size() == 0);
}

TEST(LifetimePolicy, ManualLifetimePolicyRetiresExplicitly) {
    loom::DeletionQueue queue;
    queue.setCurrentRetireValue(3);

    auto policy_ptr = loom::createManualLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;
    ASSERT_TRUE(std::string_view(policy.name()) == "ManualLifetimePolicy");

    auto token = policy.acquire();
    ASSERT_TRUE(token);

    int destroyed = 0;
    ASSERT_TRUE(policy.retire(*token, queue, [&destroyed] { ++destroyed; }));
    policy.collectGarbage(queue, 3);
    ASSERT_TRUE(destroyed == 1);
}

TEST(LifetimePolicy, RefCountRetainsUntilLastRelease) {
    loom::DeletionQueue queue;
    queue.setCurrentRetireValue(0);

    auto policy_ptr = loom::createRefCountLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;
    ASSERT_TRUE(std::string_view(policy.name()) == "RefCountLifetimePolicy");

    auto token = policy.acquire();
    ASSERT_TRUE(token);
    ASSERT_TRUE(policy.retain(*token));

    int destroyed = 0;
    ASSERT_TRUE(policy.release(*token, queue, [&destroyed] { ++destroyed; }));
    EXPECT_EQ(queue.size(), 0u);
    EXPECT_EQ(destroyed, 0);

    ASSERT_TRUE(policy.release(*token, queue, [&destroyed] { ++destroyed; }));
    EXPECT_EQ(queue.size(), 1u);
    policy.collectGarbage(queue, 0);
    EXPECT_EQ(destroyed, 1);
}

TEST(LifetimePolicy, RefCountRejectsUnknownTokens) {
    loom::DeletionQueue queue;
    auto policy_ptr = loom::createRefCountLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;

    auto retained = policy.retain(999);
    ASSERT_FALSE(retained);
    EXPECT_EQ(retained.error().code, loom::Error::Code::InvalidLifetimeToken);

    auto released = policy.release(999, queue, [] {});
    ASSERT_FALSE(released);
    EXPECT_EQ(released.error().code, loom::Error::Code::InvalidLifetimeToken);
}

TEST(LifetimePolicy, RefCountRetireDropsOneReference) {
    loom::DeletionQueue queue;
    queue.setCurrentRetireValue(0);

    auto policy_ptr = loom::createRefCountLifetimePolicy();
    ASSERT_TRUE(policy_ptr);
    loom::LifetimePolicy& policy = *policy_ptr;

    auto token = policy.acquire();
    ASSERT_TRUE(token);
    ASSERT_TRUE(policy.retain(*token));

    int destroyed = 0;
    ASSERT_TRUE(policy.retire(*token, queue, [&destroyed] { ++destroyed; }));
    EXPECT_EQ(queue.size(), 0u);
    ASSERT_TRUE(policy.retire(*token, queue, [&destroyed] { ++destroyed; }));
    EXPECT_EQ(queue.size(), 1u);
    policy.collectGarbage(queue, 0);
    EXPECT_EQ(destroyed, 1);
}

TEST(LifetimePolicy, PolicyHasNoSyncSurface) {
    static_assert(!HasTimelineQuery<loom::LifetimePolicy>);
    static_assert(!HasSyncPolicyAccess<loom::LifetimePolicy>);
    ASSERT_TRUE(true);
}
