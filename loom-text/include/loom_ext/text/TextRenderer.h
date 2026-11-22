#pragma once

#include <loom_ext/text/TextTypes.h>

#include <loom/Loom.h>

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace loom::text {

class FontAtlas;

struct TextRendererOptions {
    std::string shader_dir;
    std::string vertex_shader = "text.vert.spv";
    std::string fragment_shader = "text.frag.spv";
    uint32_t    max_vertices = 65536;
    loom::SamplerDesc sampler = [] {
        loom::SamplerDesc desc;
        desc.min_filter = loom::FilterMode::Linear;
        desc.mag_filter = loom::FilterMode::Linear;
        desc.mipmap_mode = loom::MipmapMode::Nearest;
        desc.address_u = loom::AddressMode::ClampToEdge;
        desc.address_v = loom::AddressMode::ClampToEdge;
        desc.address_w = loom::AddressMode::ClampToEdge;
        return desc;
    }();
};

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

    static loom::Expected<TextRenderer, TextError> create(
        loom::Renderer& renderer, const FontAtlas& atlas,
        const TextRendererOptions& options = {});

    loom::Expected<TextUpdateStats, TextError> update(
        loom::Renderer& renderer, const FontAtlas& atlas,
        std::span<const TextLine> lines, uint32_t width, uint32_t height,
        const TextLayoutOptions& layout = {});

    loom::Expected<TextUpdateStats, TextError> updateBlocks(
        loom::Renderer& renderer, const FontAtlas& atlas,
        std::span<const TextBlock> blocks, uint32_t width, uint32_t height);

    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::text
