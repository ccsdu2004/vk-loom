#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiPainter.h>
#include <loom_ext/ui/UiResourceRegistry.h>

#include <cstdint>
#include <memory>
#include <string>

namespace loom {
class CommandBuffer;
class Renderer;
}  // namespace loom

namespace loom::ui {

/// Loom-backed UiPainter. Collects solid/textured quads into one vertex
/// buffer, batches by texture + clip, and submits them through a
/// CommandBuffer at end(). The renderer keeps its own shader/material and a
/// 1x1 white texture for solid fills.
class LOOM_UI_API UiRenderTarget final : public UiPainter {
public:
    struct Stats {
        std::uint32_t draw_calls = 0;
        std::uint32_t vertices = 0;
        std::uint32_t clipped_draws = 0;
        std::uint32_t skipped_draws = 0;
    };

    explicit UiRenderTarget(loom::Renderer& renderer,
                            std::string shader_dir = {});
    ~UiRenderTarget() override;

    UiRenderTarget(const UiRenderTarget&) = delete;
    UiRenderTarget& operator=(const UiRenderTarget&) = delete;
    UiRenderTarget(UiRenderTarget&&) noexcept;
    UiRenderTarget& operator=(UiRenderTarget&&) noexcept;

    bool valid() const noexcept;

    void begin(std::uint32_t width, std::uint32_t height);
    void end(loom::CommandBuffer& command_buffer);

    Vec2 size() const noexcept override;
    const Stats& stats() const noexcept;

    UiResourceRegistry& textures() noexcept;
    const UiResourceRegistry& textures() const noexcept;

    void fillRect(const Rect& rect, Color color,
                  float corner_radius = 0.0f) override;
    void drawTexture(const Rect& rect, TextureHandle texture, const Rect& uv,
                     Color tint) override;
    void pushClip(const Rect& rect) override;
    void pushClipRounded(const Rect& rect, float corner_radius) override;
    void popClip() override;
    void pushTransform(const Transform2D& transform) override;
    void popTransform() override;
    TextureHandle resolveTexture(std::string_view key,
                                 Vec2* size = nullptr) const override;

    /// Enables stencil-based rounded clipping. The pass must include a
    /// depth/stencil attachment (for example D24S8).
    void setStencilEnabled(bool enabled) noexcept;
    bool stencilEnabled() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
