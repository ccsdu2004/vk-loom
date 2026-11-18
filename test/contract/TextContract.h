#pragma once

#include <gtest/gtest.h>

#include <loom_ext/text/Text.h>

TEST(ExtensionLibraries, TextLayoutAndUtf8) {
    loom::text::TextLayoutOptions options;
    EXPECT_FLOAT_EQ(options.line_gap, 10.0f);
    const std::vector<uint32_t> codepoints =
        loom::text::decodeUtf8("Loom");
    EXPECT_EQ(codepoints.size(), 4u);
    EXPECT_EQ(codepoints.front(), static_cast<uint32_t>('L'));
}

TEST(ExtensionLibraries, TextUsesExportedSymbols) {
    loom::text::FontAtlas atlas;
    EXPECT_EQ(atlas.width(), 0u);
    EXPECT_EQ(atlas.height(), 0u);
    EXPECT_TRUE(atlas.pixels().empty());
    EXPECT_EQ(atlas.glyph(16, 'A'), nullptr);
    EXPECT_EQ(atlas.metrics(16), nullptr);

    loom::text::TextRenderer renderer;
    (void)renderer;
}
