#pragma once

#include <gtest/gtest.h>

#include <loom/import/Ktx.h>

#include <string>

#ifndef LOOM_TEST_ASSET_DIR
#define LOOM_TEST_ASSET_DIR "assets"
#endif

namespace {

std::string ktxAsset(const char* name) {
    return std::string(LOOM_TEST_ASSET_DIR) + "/" + name;
}

}  // namespace

TEST(KtxImporter, MissingFileReturnsNotFound) {
    auto result = loom::importKTX(ktxAsset("missing.ktx"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, loom::Error::Code::TextureFileNotFound);
}

TEST(KtxImporter, ImportsRgba8ArrayWithMipCount) {
    auto result = loom::importKTX(ktxAsset("arrays.ktx"));
    ASSERT_TRUE(result) << result.error().message;

    EXPECT_EQ(result->desc.format, loom::TextureFormat::RGBA8_UNORM);
    EXPECT_EQ(result->desc.width, 4u);
    EXPECT_EQ(result->desc.height, 4u);
    EXPECT_EQ(result->desc.mip_levels, 3u);
    EXPECT_EQ(result->desc.array_layers, 2u);
    EXPECT_EQ(result->pixels.size(), 4u * 4u * 4u * 2u);
}
