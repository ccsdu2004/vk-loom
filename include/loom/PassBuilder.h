#pragma once

#include <loom/Predef.h>
#include <loom/ResourceDesc.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace loom {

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
