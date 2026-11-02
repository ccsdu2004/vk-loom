#pragma once

#include <gtest/gtest.h>

#include <loom/policy/PresentPolicy.h>

#include <array>
#include <string>
#include <string_view>

TEST(PresentPolicy, VSyncPrefersFifo) {
    auto policy = loom::createVSyncPresentPolicy();
    ASSERT_TRUE(policy);
    EXPECT_EQ(std::string_view(policy->name()), "VSyncPresentPolicy");
    EXPECT_EQ(policy->preferredMode(), loom::PresentMode::Fifo);
    EXPECT_EQ(policy->frameRateLimit(), 0u);

    const std::array<loom::PresentMode, 2> supported = {
        loom::PresentMode::Mailbox, loom::PresentMode::Fifo};
    EXPECT_EQ(policy->resolveMode(supported), loom::PresentMode::Fifo);
}

TEST(PresentPolicy, MailboxFallsBackToFifo) {
    auto policy = loom::createMailboxPresentPolicy();
    ASSERT_TRUE(policy);
    EXPECT_EQ(policy->preferredMode(), loom::PresentMode::Mailbox);

    const std::array<loom::PresentMode, 1> supported = {
        loom::PresentMode::Fifo};

    testing::internal::CaptureStderr();
    const loom::PresentMode resolved = policy->resolveMode(supported);
    const std::string warnings = testing::internal::GetCapturedStderr();

    EXPECT_EQ(resolved, loom::PresentMode::Fifo);
    EXPECT_NE(warnings.find("Mailbox"), std::string::npos);
}

TEST(PresentPolicy, FixedRateReportsLimit) {
    auto policy = loom::createFixedRatePresentPolicy(60);
    ASSERT_TRUE(policy);
    EXPECT_EQ(std::string_view(policy->name()), "FixedRatePresentPolicy");
    EXPECT_EQ(policy->frameRateLimit(), 60u);

    auto unlimited = loom::createUnlimitedPresentPolicy();
    ASSERT_TRUE(unlimited);
    EXPECT_EQ(unlimited->frameRateLimit(), 0u);
    EXPECT_EQ(unlimited->preferredMode(), loom::PresentMode::Immediate);
}
