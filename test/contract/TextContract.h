#pragma once

#include <gtest/gtest.h>

#include <loom_ext/text/Text.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace {

inline loom::text::FontAtlasOptions atlasOptions(
    std::vector<int> sizes, std::string sample_text) {
    loom::text::FontAtlasOptions options;
    options.sizes = std::move(sizes);
    options.sample_text = std::move(sample_text);
    return options;
}

inline loom::Expected<loom::text::FontAtlas, loom::text::TextError>
loadTestAtlas(loom::text::FontAtlasOptions options) {
    return loom::text::FontAtlas::load(LOOM_TEST_FONT_PATH,
                                       std::move(options));
}

}  // namespace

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
    EXPECT_FALSE(atlas.hasSize(16));
    EXPECT_FALSE(atlas.hasGlyph(16, 'A'));

    loom::text::TextRenderer renderer;
    (void)renderer;
}

TEST(TextContract, AtlasQueriesAndMeasure) {
    auto options = atlasOptions({20}, "A");
    options.preload_ascii = false;
    auto loaded = loadTestAtlas(std::move(options));
    ASSERT_TRUE(loaded);
    const loom::text::FontAtlas& atlas = *loaded;
    EXPECT_TRUE(atlas.hasSize(20));
    EXPECT_FALSE(atlas.hasSize(21));
    EXPECT_EQ(atlas.nearestSize(21), 20);
    EXPECT_EQ(atlas.nearestSize(8), 20);
    EXPECT_TRUE(atlas.hasGlyph(20, 'A'));
    EXPECT_FALSE(atlas.hasGlyph(20, 'Z'));

    const std::vector<loom::text::TextLine> lines = {
        {"A", 20, glm::vec4(1.0f), {}}};
    const loom::text::TextMetrics metrics =
        loom::text::TextLayout::measure(atlas, lines, 200, 100);
    EXPECT_GT(metrics.width, 0.0f);
    EXPECT_GT(metrics.height, 0.0f);
}

TEST(TextContract, WordWrapRespectsWidth) {
    auto loaded = loadTestAtlas(atlasOptions({20}, "a "));
    ASSERT_TRUE(loaded);
    const loom::text::FontAtlas& atlas = *loaded;
    const loom::text::Glyph* glyph = atlas.glyph(20, static_cast<uint32_t>("a"[0]));
    ASSERT_NE(glyph, nullptr);
    const std::vector<loom::text::TextLine> lines = {
        {"a a a a", 20, glm::vec4(1.0f), {}}};

    loom::text::TextLayoutOptions options;
    options.wrap_width = static_cast<float>(glyph->advance) * 1.25f;
    options.word_wrap = true;
    const loom::text::TextLayoutResult wrapped =
        loom::text::TextLayout::build(atlas, lines, 400, 200, options);
    EXPECT_EQ(wrapped.lines.size(), 4u);
    for (const auto& line : wrapped.lines) {
        EXPECT_LE(line.text_width, options.wrap_width + 0.01f);
    }

    options.wrap_width = 0.0f;
    const loom::text::TextLayoutResult unwrapped =
        loom::text::TextLayout::build(atlas, lines, 400, 200, options);
    EXPECT_EQ(unwrapped.lines.size(), 1u);
}

TEST(TextContract, MissingFontReturnsError) {
    auto loaded = loom::text::FontAtlas::load(
        LOOM_TEST_FONT_PATH "_does_not_exist.ttf",
        atlasOptions({20}, "Loom"));
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code,
              loom::text::TextErrorCode::FontFileNotFound);
    EXPECT_FALSE(loaded.error().message.empty());
}

TEST(TextContract, EmptySizesRejected) {
    auto loaded = loadTestAtlas(atlasOptions({}, "Loom"));
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, loom::text::TextErrorCode::EmptySizes);
}

TEST(TextContract, InvalidSizeRejected) {
    auto loaded = loadTestAtlas(atlasOptions({0}, "Loom"));
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, loom::text::TextErrorCode::InvalidSize);
}

TEST(TextContract, InvalidAtlasSizeRejected) {
    loom::text::FontAtlasOptions options = atlasOptions({20}, "Loom");
    options.atlas_width = 0;
    auto loaded = loadTestAtlas(options);
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code,
              loom::text::TextErrorCode::InvalidAtlasSize);
}

TEST(TextContract, InvalidUtf8IsObserved) {
    const std::string invalid("\xC3\x28", 2);
    const loom::text::Utf8DecodeResult decoded =
        loom::text::decodeUtf8Result(invalid);
    EXPECT_EQ(decoded.invalid_sequences, 1u);
    ASSERT_EQ(decoded.codepoints.size(), 2u);
    EXPECT_EQ(decoded.codepoints[0], static_cast<uint32_t>('?'));
    EXPECT_EQ(decoded.codepoints[1], static_cast<uint32_t>('('));

    const std::string truncated("\xE2\x82", 2);
    const loom::text::Utf8DecodeResult cutoff =
        loom::text::decodeUtf8Result(truncated);
    EXPECT_EQ(cutoff.invalid_sequences, 1u);
    ASSERT_EQ(cutoff.codepoints.size(), 1u);
    EXPECT_EQ(cutoff.codepoints[0], static_cast<uint32_t>('?'));

    const loom::text::Utf8DecodeResult valid =
        loom::text::decodeUtf8Result("Loom");
    EXPECT_EQ(valid.invalid_sequences, 0u);
    EXPECT_EQ(valid.codepoints.size(), 4u);
}

TEST(TextContract, MissingGlyphIsCounted) {
    loom::text::FontAtlasOptions options = atlasOptions({20}, "A");
    options.preload_ascii = false;
    auto loaded = loadTestAtlas(options);
    ASSERT_TRUE(loaded);
    const loom::text::FontAtlas& atlas = *loaded;

    const std::array<loom::text::TextLine, 1> lines = {
        loom::text::TextLine{"AB", 20, glm::vec4(1.0f), {}}};
    const loom::text::TextLayoutResult layout =
        loom::text::TextLayout::build(atlas, lines, 200, 100,
                                      loom::text::TextLayoutOptions{});
    ASSERT_EQ(layout.lines.size(), 1u);
    EXPECT_EQ(layout.missing_glyphs, 1u);
    EXPECT_EQ(layout.unknown_sizes, 0u);
    EXPECT_GT(layout.lines.front().text_width, 0.0f);

    std::vector<loom::text::TextVertex> vertices;
    loom::text::TextMeshBuilder::build(atlas, layout, 200, 100, vertices);
    EXPECT_FALSE(vertices.empty());
}

TEST(TextContract, UnknownSizeIsCounted) {
    auto loaded = loadTestAtlas(atlasOptions({20}, "Loom"));
    ASSERT_TRUE(loaded);
    const std::array<loom::text::TextLine, 1> lines = {
        loom::text::TextLine{"Loom", 99, glm::vec4(1.0f), {}}};
    const loom::text::TextLayoutResult layout =
        loom::text::TextLayout::build(*loaded, lines, 200, 100,
                                      loom::text::TextLayoutOptions{});
    EXPECT_TRUE(layout.lines.empty());
    EXPECT_EQ(layout.unknown_sizes, 1u);
    EXPECT_EQ(layout.missing_glyphs, 0u);
}

TEST(TextContract, AtlasFullReturnsError) {
    loom::text::FontAtlasOptions options = atlasOptions({64}, "W");
    options.preload_ascii = false;
    options.atlas_width = 8;
    options.atlas_height = 8;
    options.padding = 1;
    auto loaded = loadTestAtlas(options);
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, loom::text::TextErrorCode::AtlasFull);
}

TEST(TextContract, AlignmentUsesXAndYConsistently) {
    auto loaded = loadTestAtlas(atlasOptions({20}, "Loom"));
    ASSERT_TRUE(loaded);
    const loom::text::FontAtlas& atlas = *loaded;
    const std::array<loom::text::TextLine, 1> lines = {
        loom::text::TextLine{"Loom", 20, glm::vec4(1.0f), {}}};

    loom::text::TextLayoutOptions left;
    left.align = loom::text::TextAlign::Left;
    left.x = 10.0f;
    left.y = 30.0f;
    left.vertical_align = loom::text::TextVerticalAlign::Top;
    const loom::text::TextLayoutResult left_layout =
        loom::text::TextLayout::build(atlas, lines, 400, 200, left);
    ASSERT_EQ(left_layout.lines.size(), 1u);
    EXPECT_FLOAT_EQ(left_layout.lines.front().line_start_x, 10.0f);
    EXPECT_FLOAT_EQ(left_layout.block_top, 30.0f);

    loom::text::TextLayoutOptions right = left;
    right.align = loom::text::TextAlign::Right;
    const loom::text::TextLayoutResult right_layout =
        loom::text::TextLayout::build(atlas, lines, 400, 200, right);
    ASSERT_EQ(right_layout.lines.size(), 1u);
    EXPECT_FLOAT_EQ(right_layout.lines.front().line_start_x,
                    400.0f - right_layout.max_width - 10.0f);

    loom::text::TextLayoutOptions center = left;
    center.align = loom::text::TextAlign::Center;
    const loom::text::TextLayoutResult center_layout =
        loom::text::TextLayout::build(atlas, lines, 400, 200, center);
    ASSERT_EQ(center_layout.lines.size(), 1u);
    EXPECT_FLOAT_EQ(center_layout.lines.front().line_start_x,
                    (400.0f - center_layout.max_width) * 0.5f + 10.0f);

    loom::text::TextLayoutOptions centered_vertical = center;
    centered_vertical.vertical_align = loom::text::TextVerticalAlign::Center;
    centered_vertical.y = 5.0f;
    const loom::text::TextLayoutResult centered_layout =
        loom::text::TextLayout::build(atlas, lines, 400, 200,
                                      centered_vertical);
    ASSERT_EQ(centered_layout.lines.size(), 1u);
    EXPECT_FLOAT_EQ(centered_layout.block_top,
                    (200.0f - centered_layout.total_height) * 0.5f + 5.0f);
}

#ifdef LOOM_TEST_HAS_VULKAN
namespace {

loom::Expected<loom::Renderer, loom::Error> tryHeadlessRenderer() {
    return loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
}

}  // namespace

TEST(TextContract, MissingShaderReturnsError) {
    auto renderer = tryHeadlessRenderer();
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }
    auto loaded = loadTestAtlas(atlasOptions({20}, "Loom"));
    ASSERT_TRUE(loaded);

    loom::text::TextRendererOptions options;
    options.shader_dir = "this/shader/dir/does/not/exist";
    auto text = loom::text::TextRenderer::create(*renderer, *loaded, options);
    ASSERT_FALSE(text);
    EXPECT_EQ(text.error().code,
              loom::text::TextErrorCode::ShaderNotFound);
}

TEST(TextContract, TextTooLongReturnsError) {
    auto renderer = tryHeadlessRenderer();
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }
    auto loaded = loadTestAtlas(atlasOptions({20}, "AB"));
    ASSERT_TRUE(loaded);

    loom::text::TextRendererOptions options;
    options.max_vertices = 1;
    options.shader_dir = LOOM_TEST_TEXT_SHADER_DIR;
    auto text = loom::text::TextRenderer::create(*renderer, *loaded, options);
    ASSERT_TRUE(text);

    const std::array<loom::text::TextLine, 1> lines = {
        loom::text::TextLine{"AB", 20, glm::vec4(1.0f), {}}};
    auto updated = text->update(*renderer, *loaded, lines, 64, 64);
    ASSERT_FALSE(updated);
    EXPECT_EQ(updated.error().code,
              loom::text::TextErrorCode::TextTooLong);
}

TEST(TextContract, PainterDrawsUserCentricText) {
    auto renderer = tryHeadlessRenderer();
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }
    auto loaded = loadTestAtlas(atlasOptions({20}, "A"));
    ASSERT_TRUE(loaded);

    loom::text::TextRendererOptions options;
    options.shader_dir = LOOM_TEST_TEXT_SHADER_DIR;
    auto painter = loom::text::TextPainter::create(*renderer, *loaded, options);
    ASSERT_TRUE(painter);

    painter->begin(64, 64);
    loom::text::TextDraw text;
    text.text = "A";
    text.size = 20;
    text.position = {8.0f, 8.0f};
    text.color = glm::vec4(1.0f, 0.5f, 0.25f, 1.0f);
    const loom::text::TextMetrics metrics = painter->measure(text);
    EXPECT_GT(metrics.width, 0.0f);
    EXPECT_GT(metrics.height, 0.0f);

    painter->draw(text);
    auto updated = painter->end(*renderer);
    ASSERT_TRUE(updated);
    EXPECT_GT(updated->vertex_count, 0u);
    EXPECT_EQ(updated->draw_ranges, 1u);
}

TEST(TextContract, UpdateReportsLayoutStatistics) {
    auto renderer = tryHeadlessRenderer();
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }
    loom::text::FontAtlasOptions atlas_options = atlasOptions({20}, "A");
    atlas_options.preload_ascii = false;
    auto loaded = loadTestAtlas(atlas_options);
    ASSERT_TRUE(loaded);

    loom::text::TextRendererOptions options;
    options.shader_dir = LOOM_TEST_TEXT_SHADER_DIR;
    auto text = loom::text::TextRenderer::create(*renderer, *loaded, options);
    ASSERT_TRUE(text);

    const std::array<loom::text::TextLine, 1> lines = {
        loom::text::TextLine{"AB", 20, glm::vec4(1.0f), {}}};
    auto updated = text->update(*renderer, *loaded, lines, 64, 64);
    ASSERT_TRUE(updated);
    EXPECT_GT(updated->vertex_count, 0u);
    EXPECT_EQ(updated->missing_glyphs, 1u);
    EXPECT_EQ(updated->draw_ranges, 1u);
}
#endif  // LOOM_TEST_HAS_VULKAN
