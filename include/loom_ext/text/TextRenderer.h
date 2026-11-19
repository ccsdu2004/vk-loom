#pragma once

#include <loom_ext/text/TextTypes.h>

#include <loom/Loom.h>

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace loom::text {

class FontAtlas;

class LOOM_TEXT_API TextRenderer {
public:
    struct DrawRange {
        uint32_t first = 0;
        uint32_t count = 0;
    };

    TextRenderer();
    ~TextRenderer();
    TextRenderer(TextRenderer&&) noexcept;
    TextRenderer& operator=(TextRenderer&&) noexcept;
    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    bool initialize(loom::Renderer& renderer, const FontAtlas& atlas,
                    const std::string& shader_dir, std::string& error,
                    const std::string& fragment_shader = "text.frag.spv");

    bool update(loom::Renderer& renderer, std::span<const TextLine> lines,
                uint32_t width, uint32_t height, std::string& error,
                const TextLayoutOptions& layout = {});

    bool updateBlocks(loom::Renderer& renderer,
                      std::span<const TextBlock> blocks, uint32_t width,
                      uint32_t height, std::string& error);

    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::text
