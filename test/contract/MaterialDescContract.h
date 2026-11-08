#pragma once

#include <gtest/gtest.h>

#include <loom/Material.h>
#include <loom/internal/ResourceFactory.h>

TEST(MaterialDesc, FailsWhenShaderMissing) {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";

    auto result = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code,
              loom::Error::Code::InvalidMaterialMissingShader);
}

TEST(MaterialDesc, FailsOnDuplicateBinding) {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    desc.uniform_buffers.push_back({0, 16});
    desc.image_views.push_back({0});

    auto result = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code,
              loom::Error::Code::InvalidMaterialDuplicateBinding);
}

TEST(MaterialDesc, FailsOnDuplicateStorageBinding) {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    desc.storage_buffers.push_back({1});
    desc.image_views.push_back({1});

    auto result = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code,
              loom::Error::Code::InvalidMaterialDuplicateBinding);
}

TEST(MaterialDesc, FailsOnEmptyPushConstantRange) {
    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    desc.push_constants.push_back({0, 0});

    auto result = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::InvalidMaterialBinding);
}

TEST(MaterialDesc, DefaultsAreStable) {
    loom::MaterialDesc desc;
    EXPECT_FALSE(desc.requires_depth);
    EXPECT_TRUE(desc.depth_test);
    EXPECT_TRUE(desc.depth_write);
    EXPECT_EQ(desc.blend_mode, loom::BlendMode::Opaque);
    EXPECT_EQ(desc.cull_mode, loom::CullMode::Back);
    EXPECT_TRUE(desc.uniform_buffers.empty());
    EXPECT_TRUE(desc.storage_buffers.empty());
    EXPECT_TRUE(desc.image_views.empty());
    EXPECT_TRUE(desc.push_constants.empty());
}
