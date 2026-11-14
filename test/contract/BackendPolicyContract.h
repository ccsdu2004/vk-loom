#pragma once

#include <gtest/gtest.h>

#include <loom/policy/BackendPolicy.h>

#include <string_view>

TEST(BackendPolicy, DynamicRenderingSupportsComputeAndDynamic) {
    auto policy = loom::createDynamicRenderingBackend();
    ASSERT_TRUE(policy);
    EXPECT_TRUE(policy->supportsComputePasses());
    EXPECT_FALSE(policy->supportsSubpassInput());
    EXPECT_TRUE(policy->supportsDynamicRendering());
    EXPECT_EQ(std::string_view(policy->name()), "DynamicRenderingBackend");
}

TEST(BackendPolicy, LegacyRenderPassRejectsCompute) {
    auto policy = loom::createLegacyRenderPassBackend();
    ASSERT_TRUE(policy);
    EXPECT_FALSE(policy->supportsComputePasses());
    EXPECT_TRUE(policy->supportsSubpassInput());
    EXPECT_FALSE(policy->supportsDynamicRendering());
    EXPECT_EQ(std::string_view(policy->name()), "LegacyRenderPassBackend");
}

TEST(BackendPolicy, NamesAreStable) {
    EXPECT_STREQ(loom::createDynamicRenderingBackend()->name(),
                 "DynamicRenderingBackend");
    EXPECT_STREQ(loom::createLegacyRenderPassBackend()->name(),
                 "LegacyRenderPassBackend");
}
