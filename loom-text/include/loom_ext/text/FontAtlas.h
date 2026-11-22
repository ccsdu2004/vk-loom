#pragma once

#include <loom_ext/text/TextTypes.h>

#include <loom/Error.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace loom::text {

struct FontAtlasOptions {
    std::vector<int> sizes{32};
    std::string      sample_text;
    GlyphRenderMode  render_mode = GlyphRenderMode::Bitmap;
    bool             preload_ascii = true;
    uint32_t         atlas_width = 2048;
    uint32_t         atlas_height = 2048;
    uint32_t         padding = 2;
};

class LOOM_TEXT_API FontAtlas {
public:
    FontAtlas();
    ~FontAtlas();
    FontAtlas(FontAtlas&&) noexcept;
    FontAtlas& operator=(FontAtlas&&) noexcept;
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    // Creates a new atlas. The previous state of the returned object is always
    // clean: on failure no FreeType resources are retained.
    static loom::Expected<FontAtlas, TextError> load(
        std::string path, const FontAtlasOptions& options = {});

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
