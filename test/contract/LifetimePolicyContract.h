#pragma once

#include "TestFramework.h"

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

LOOM_TEST(AcquireReturnsLiveToken) {
    loom::AutoLifetimePolicy policy;
    auto token = policy.acquire();
    LOOM_CHECK(token);
    LOOM_CHECK(*token != loom::kInvalidLifetimeToken);
    LOOM_CHECK(std::string_view(policy.name()) == "AutoLifetimePolicy");
}

LOOM_TEST(AcquireReturnsUniqueTokens) {
    loom::AutoLifetimePolicy policy;
    auto first = policy.acquire();
    auto second = policy.acquire();
    LOOM_CHECK(first);
    LOOM_CHECK(second);
    LOOM_CHECK(*first != *second);
    LOOM_CHECK(policy.name() != nullptr);
}

LOOM_TEST(RetireSchedulesDeletion) {
    loom::DeletionQueue queue;
    queue.setCurrentRetireValue(5);

    loom::AutoLifetimePolicy policy;
    auto token = policy.acquire();
    LOOM_CHECK(token);

    int destroyed = 0;
    auto retired = policy.retire(*token, queue, [&destroyed] { ++destroyed; });
    LOOM_CHECK(retired);
    LOOM_CHECK(queue.size() == 1);
    LOOM_CHECK(destroyed == 0);

    policy.collectGarbage(queue, 4);
    LOOM_CHECK(destroyed == 0);
    LOOM_CHECK(queue.size() == 1);

    policy.collectGarbage(queue, 5);
    LOOM_CHECK(destroyed == 1);
    LOOM_CHECK(queue.size() == 0);
}

LOOM_TEST(RetireUnknownTokenFails) {
    loom::DeletionQueue queue;
    loom::AutoLifetimePolicy policy;

    auto retired = policy.retire(999, queue, [] {});
    LOOM_CHECK(!retired);
    LOOM_CHECK(retired.error().code == loom::Error::Code::InvalidLifetimeToken);
    LOOM_CHECK(queue.size() == 0);
}

LOOM_TEST(RetireTwiceFails) {
    loom::DeletionQueue queue;
    loom::AutoLifetimePolicy policy;

    auto token = policy.acquire();
    LOOM_CHECK(token);
    LOOM_CHECK(policy.retire(*token, queue, [] {}));

    auto retired_again = policy.retire(*token, queue, [] {});
    LOOM_CHECK(!retired_again);
    LOOM_CHECK(retired_again.error().code ==
               loom::Error::Code::InvalidLifetimeToken);
}

LOOM_TEST(CollectGarbageRespectsTimeline) {
    loom::DeletionQueue queue;
    loom::AutoLifetimePolicy policy;

    queue.setCurrentRetireValue(5);
    auto early = policy.acquire();
    LOOM_CHECK(early);
    int destroyed = 0;
    LOOM_CHECK(policy.retire(*early, queue, [&destroyed] { ++destroyed; }));

    queue.setCurrentRetireValue(10);
    auto late = policy.acquire();
    LOOM_CHECK(late);
    LOOM_CHECK(policy.retire(*late, queue, [&destroyed] { ++destroyed; }));

    policy.collectGarbage(queue, 9);
    LOOM_CHECK(destroyed == 1);
    LOOM_CHECK(queue.size() == 1);

    policy.collectGarbage(queue, 10);
    LOOM_CHECK(destroyed == 2);
    LOOM_CHECK(queue.size() == 0);
}

LOOM_TEST(ManualLifetimePolicyRetiresExplicitly) {
    loom::DeletionQueue queue;
    queue.setCurrentRetireValue(3);

    loom::ManualLifetimePolicy policy;
    LOOM_CHECK(std::string_view(policy.name()) == "ManualLifetimePolicy");

    auto token = policy.acquire();
    LOOM_CHECK(token);

    int destroyed = 0;
    LOOM_CHECK(policy.retire(*token, queue, [&destroyed] { ++destroyed; }));
    policy.collectGarbage(queue, 3);
    LOOM_CHECK(destroyed == 1);
}

LOOM_TEST(PolicyHasNoSyncSurface) {
    static_assert(!HasTimelineQuery<loom::LifetimePolicy>);
    static_assert(!HasSyncPolicyAccess<loom::LifetimePolicy>);
    LOOM_CHECK(true);
}
