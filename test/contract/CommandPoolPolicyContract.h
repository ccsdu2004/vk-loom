#pragma once

#include <gtest/gtest.h>

#include <loom/policy/CommandPoolPolicy.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>
#include <thread>
#include <vector>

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

TEST(CommandPoolPolicy, ConcurrentAcquireAndReleaseIsSafe) {
    auto policy = loom::createPerThreadCommandPool();
    ASSERT_TRUE(policy);

    constexpr int kThreads = 8;
    constexpr int kIterations = 200;

    // No Vulkan device is initialized. With a null VkDevice acquire() only
    // allocates CPU-side bookkeeping and never populates pools_. The
    // pool()/commandBuffer() accessors live on the internal Vulkan policy
    // interface, whose header is not on this CPU-only target's include path,
    // so this test covers the public acquire/release concurrency contract.
    std::atomic<int> failures{0};
    std::vector<std::vector<loom::CommandPoolToken>> acquired(kThreads);

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&policy, &failures, &acquired, i] {
            std::vector<loom::CommandPoolToken>& thread_tokens =
                acquired[static_cast<std::size_t>(i)];
            thread_tokens.reserve(kIterations);
            for (int j = 0; j < kIterations; ++j) {
                auto token = policy->acquire(static_cast<uint32_t>(i % 3));
                if (!token || *token == loom::kInvalidCommandPoolToken) {
                    ++failures;
                    continue;
                }

                thread_tokens.push_back(*token);
                policy->release(*token);
            }
        });
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    EXPECT_EQ(failures.load(), 0);

    std::set<loom::CommandPoolToken> unique_tokens;
    std::size_t total = 0;
    for (const auto& thread_tokens : acquired) {
        for (loom::CommandPoolToken token : thread_tokens) {
            unique_tokens.insert(token);
            ++total;
        }
    }

    EXPECT_EQ(total, static_cast<std::size_t>(kThreads) * kIterations);
    EXPECT_EQ(unique_tokens.size(), total);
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
