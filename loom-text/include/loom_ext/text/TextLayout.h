#pragma once

#include <loom_ext/text/TextTypes.h>

#include <cstdint>
#include <vector>

namespace loom::text {

class FontAtlas;

// Resolved position of one text line inside a block. Pointers refer to the
// caller-provided TextLine span and FontAtlas, both of which must outlive the
// layout result.
struct TextLineLayout {
    const TextLine*       line = nullptr;
    std::vector<uint32_t> codepoints;
    const FontMetrics*    metrics = nullptr;
    float                 text_width = 0.0f;
    float                 line_start_x = 0.0f;
    float                 baseline = 0.0f;
};

struct TextLayoutResult {
    std::vector<TextLineLayout> lines;
    TextLayoutOptions           options;
    float                       max_width = 0.0f;
    float                       total_height = 0.0f;
    float                       block_left = 0.0f;
    float                       block_top = 0.0f;
    uint32_t                    missing_glyphs = 0;
    uint32_t                    unknown_sizes = 0;
    uint32_t                    invalid_utf8 = 0;
};

class LOOM_TEXT_API TextLayout {
public:
    static TextLayoutResult build(const FontAtlas& atlas,
                                  std::span<const TextLine> lines,
                                  uint32_t width, uint32_t height,
                                  const TextLayoutOptions& options);
};

class LOOM_TEXT_API TextMeshBuilder {
public:
    static void build(const FontAtlas& atlas,
                      const TextLayoutResult& layout, uint32_t width,
                      uint32_t height, std::vector<TextVertex>& vertices);
};

}  // namespace loom::text
