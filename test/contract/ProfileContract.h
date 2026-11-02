#pragma once

#include <gtest/gtest.h>

#include <loom/Profile.h>

#include <string_view>

TEST(Profile, SimplePresetIsComplete) {
    loom::Profile profile = loom::Profile::Simple();

    ASSERT_TRUE(profile.sync);
    ASSERT_TRUE(profile.lifetime);
    ASSERT_TRUE(profile.submit);
    ASSERT_TRUE(profile.backend);
    ASSERT_TRUE(profile.allocator);
    ASSERT_TRUE(profile.cull);
    ASSERT_TRUE(profile.command_pool);
    ASSERT_TRUE(profile.present);

    EXPECT_EQ(std::string_view(profile.sync->name()), "TimelineSyncPolicy");
    EXPECT_EQ(std::string_view(profile.submit->name()), "CpuSortedSubmitPolicy");
    EXPECT_EQ(std::string_view(profile.backend->name()),
              "DynamicRenderingBackend");
    EXPECT_EQ(std::string_view(profile.cull->name()), "FrustumCullPolicy");
    EXPECT_EQ(std::string_view(profile.command_pool->name()),
              "PerFrameCommandPool");
    EXPECT_EQ(std::string_view(profile.present->name()),
              "VSyncPresentPolicy");
}

TEST(Profile, CompatibleUsesLegacyAndImmediate) {
    loom::Profile profile = loom::Profile::Compatible();

    ASSERT_TRUE(profile.sync);
    ASSERT_TRUE(profile.submit);
    ASSERT_TRUE(profile.backend);
    ASSERT_TRUE(profile.lifetime);

    EXPECT_EQ(std::string_view(profile.sync->name()), "FenceArraySyncPolicy");
    EXPECT_EQ(std::string_view(profile.submit->name()),
              "ImmediateSubmitPolicy");
    EXPECT_EQ(std::string_view(profile.backend->name()),
              "LegacyRenderPassBackend");
    EXPECT_EQ(std::string_view(profile.lifetime->name()),
              "ManualLifetimePolicy");
}

TEST(Profile, LargeSceneUsesGpuPlaceholders) {
    loom::Profile profile = loom::Profile::LargeScene();

    ASSERT_TRUE(profile.submit);
    ASSERT_TRUE(profile.cull);
    ASSERT_TRUE(profile.command_pool);
    ASSERT_TRUE(profile.present);

    EXPECT_EQ(std::string_view(profile.submit->name()),
              "GpuDrivenSubmitPolicy");
    EXPECT_EQ(std::string_view(profile.cull->name()), "GpuCullPolicy");
    EXPECT_EQ(std::string_view(profile.command_pool->name()),
              "PerThreadCommandPool");
    EXPECT_EQ(std::string_view(profile.present->name()),
              "MailboxPresentPolicy");
}

TEST(Profile, ExpertLeavesAllSlotsEmpty) {
    loom::Profile profile = loom::Profile::Expert();

    EXPECT_FALSE(profile.sync);
    EXPECT_FALSE(profile.lifetime);
    EXPECT_FALSE(profile.submit);
    EXPECT_FALSE(profile.backend);
    EXPECT_FALSE(profile.allocator);
    EXPECT_FALSE(profile.cull);
    EXPECT_FALSE(profile.command_pool);
    EXPECT_FALSE(profile.present);
}
