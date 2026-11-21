#pragma once

#include <loom_ext/text/TextTypes.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace loom::text {

class LOOM_TEXT_API FontAtlas {
public:
    FontAtlas();
    ~FontAtlas();
    FontAtlas(FontAtlas&&) noexcept;
    FontAtlas& operator=(FontAtlas&&) noexcept;
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    // Safe to call repeatedly; a successful reload discards the previous face,
    // metrics and glyph cache before packing the new atlas.
    bool load(const std::string& path, std::span<const int> sizes,
              std::string_view sample_text, std::string& error,
              GlyphRenderMode render_mode = GlyphRenderMode::Bitmap,
              bool preload_ascii = true);

    const Glyph* glyph(int size, uint32_t codepoint) const;
    const FontMetrics* metrics(int size) const;

    const std::vector<std::byte>& pixels() const noexcept;
    uint32_t width() const noexcept;
    uint32_t height() const noexcept;
    const glm::vec2& solidUv() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::text
