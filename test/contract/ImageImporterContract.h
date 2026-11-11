#pragma once

#include <gtest/gtest.h>

#include <loom/import/Image.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string imageAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(ImageImporter, MissingFileReturnsNotFound) {
    auto result = loom::importTexture(imageAsset("missing.ppm"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::TextureFileNotFound);
}

TEST(ImageImporter, ImportsPpmAsRgba8) {
    auto result = loom::importTexture(imageAsset("checker.ppm"));
    ASSERT_TRUE(result);

    EXPECT_EQ(result->desc.format, loom::TextureFormat::RGBA8_SRGB);
    EXPECT_EQ(result->desc.width, 32u);
    EXPECT_EQ(result->desc.height, 32u);
    EXPECT_EQ(result->desc.mip_levels, 1u);
    EXPECT_EQ(result->desc.array_layers, 1u);
    EXPECT_EQ(result->pixels.size(), 32u * 32u * 4u);
}
