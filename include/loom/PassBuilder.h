#pragma once

#include <loom/Predef.h>
#include <loom/ResourceHandle.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace loom {

enum class TextureFormat : uint8_t {
    RGBA8_UNORM,
    RGBA8_SRGB,
    RGBA16_FLOAT,
    RGBA32_FLOAT,
    R8_UNORM,
    RG8_UNORM,
    BGRA8_UNORM,
    BGRA8_SRGB,
    R16_FLOAT,
    RG16_FLOAT,
};

struct TextureDesc {
    TextureFormat format = TextureFormat::RGBA8_SRGB;
    uint32_t      width = 0;
    uint32_t      height = 0;
    uint32_t      mip_levels = 1;
    uint32_t      array_layers = 1;
};

enum class DepthFormat : uint8_t {
    D32,
    D24S8,
    D32S8,
};

struct DepthDesc {
    DepthFormat format = DepthFormat::D32;
    uint32_t    width = 0;
    uint32_t    height = 0;
};

struct BufferDesc {
    size_t   size_bytes = 0;
    uint32_t usage_flags = 0;
};

namespace detail {
struct PassBuilderState;
}

struct SubpassDesc {
    // Color attachment written by this subpass. Empty means none.
    TextureHandle color;
    // Subpass input attachments, in subpassInput order.
    std::vector<TextureHandle> inputs;
    // When true this subpass writes the swapchain (the pass's color is
    // ignored).
    bool          write_swapchain = false;
    std::function<void(CommandBuffer&, const FrameParams&)> callback;
};

class PassBuilder {
public:
    TextureHandle createTexture(std::string_view name, TextureDesc desc);
    TextureHandle createDepth(std::string_view name, DepthDesc desc);
    BufferHandle  createBuffer(std::string_view name, BufferDesc desc);

    void read(ResourceHandle resource);
    void write(ResourceHandle resource);
    void readWrite(ResourceHandle resource);
    // Declares a texture as a subpass input attachment (legacy render pass
    // only). Multiple calls define the subpass input order.
    void inputAttachment(ResourceHandle resource);

    void writeSwapchain();
    // Declares a multi-subpass legacy render pass. The graph pass executes
    // each subpass callback in order inside one render pass instance.
    void setSubpasses(std::vector<SubpassDesc> subpasses);
    void submitItems(MaterialHandle override_material = {});
    void setCamera(const Camera& camera);
    void setCallback(
        std::function<void(CommandBuffer&, const FrameParams&)> callback);

private:
    friend class RenderGraph;

    explicit PassBuilder(detail::PassBuilderState* state) noexcept;

    detail::PassBuilderState* state_ = nullptr;
};

}  // namespace loom
