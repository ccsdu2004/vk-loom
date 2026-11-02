#pragma once

#include <gtest/gtest.h>

#include <loom/policy/CommandPoolPolicy.h>

#include <string_view>

TEST(CommandPoolPolicy, AcquireReturnsUniqueTokens) {
    auto policy = loom::createPerFrameCommandPool();
    ASSERT_TRUE(policy);
    EXPECT_EQ(std::string_view(policy->name()), "PerFrameCommandPool");

    auto first = policy->acquire(0);
    auto second = policy->acquire(1);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_NE(*first, *second);
    EXPECT_NE(*first, loom::kInvalidCommandPoolToken);

    policy->release(*first);
    policy->release(*second);
}

TEST(CommandPoolPolicy, ResetRequiresSubmittedAndTimeline) {
    auto policy = loom::createPerThreadCommandPool();
    ASSERT_TRUE(policy);

    auto token = policy->acquire(2);
    ASSERT_TRUE(token);

    auto early = policy->reset(*token, 0);
    ASSERT_FALSE(early);
    EXPECT_EQ(early.error().code, loom::Error::Code::CommandPoolInUse);

    policy->markSubmitted(*token, 10);
    auto not_consumed = policy->reset(*token, 9);
    ASSERT_FALSE(not_consumed);
    EXPECT_EQ(not_consumed.error().code, loom::Error::Code::CommandPoolInUse);

    auto consumed = policy->reset(*token, 10);
    EXPECT_TRUE(consumed);

    policy->release(*token);
}

TEST(CommandPoolPolicy, ReleaseInvalidatesToken) {
    auto policy = loom::createPerPassCommandPool();
    ASSERT_TRUE(policy);
    EXPECT_EQ(std::string_view(policy->name()), "PerPassCommandPool");

    auto token = policy->acquire(0);
    ASSERT_TRUE(token);
    policy->release(*token);

    auto rejected = policy->reset(*token, 0);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, loom::Error::Code::CommandPoolInUse);
}
