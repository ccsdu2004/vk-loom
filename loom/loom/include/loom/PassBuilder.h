#pragma once

#include <loom/Export.h>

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

enum class LoadOp : uint8_t {
    Clear,
    Load,
};

enum class DepthResolveMode : uint8_t {
    Average,
    Min,
    Max,
};

struct LOOM_API SubpassDesc {
    // Color attachment written by this subpass. `colors` takes precedence
    // and may list multiple attachments for MRT. When `write_swapchain` is
    // true, the swapchain is attachment 0.
    TextureHandle              color;
    std::vector<TextureHandle> colors;
    // Applies when this subpass first references a color/depth attachment.
    LoadOp color_load_op = LoadOp::Clear;
    LoadOp depth_load_op = LoadOp::Clear;
    // Subpass input attachments, in subpassInput order.
    std::vector<TextureHandle> inputs;
    // Optional per-subpass MSAA resolve. `resolve_color` resolves this
    // subpass's single color attachment into a single-sample texture;
    // `resolve_depth` resolves the pass depth attachment into a single-sample
    // depth texture. Sources must be multisampled. Only valid with
    // setSubpasses(), and not mixed with the pass-level resolve()/resolveDepth().
    TextureHandle    resolve_color;
    TextureHandle    resolve_depth;
    DepthResolveMode depth_resolve_mode = DepthResolveMode::Average;
    // When true this subpass writes the swapchain (the pass's color is
    // ignored).
    bool          write_swapchain = false;
    std::function<void(CommandBuffer&, const FrameParams&)> callback;
};

// Valid only for the duration of the RenderGraph::addPass() declaration
// callback. It points at a stack-owned declaration state and cannot be copied,
// moved or retained.
class LOOM_API PassBuilder {
public:
    PassBuilder(const PassBuilder&) = delete;
    PassBuilder& operator=(const PassBuilder&) = delete;
    PassBuilder(PassBuilder&&) = delete;
    PassBuilder& operator=(PassBuilder&&) = delete;

    TextureHandle createTexture(std::string_view name, TextureDesc desc);
    TextureHandle createDepth(std::string_view name, DepthDesc desc);
    BufferHandle  createBuffer(std::string_view name, BufferDesc desc);
    // Imports a caller-owned texture/buffer into the graph. The resource is
    // not destroyed by the graph and must outlive clear()/graph destruction.
    TextureHandle importTexture(std::string_view name, TextureHandle texture);
    BufferHandle  importBuffer(std::string_view name, BufferHandle buffer);

    void read(ResourceHandle resource);
    void write(ResourceHandle resource);
    void readWrite(ResourceHandle resource);
    // Declares a read of a resource written by a *previous* frame (temporal
    // history). It participates in barriers but does not create an intra-frame
    // producer dependency, so a later pass may write the same resource this
    // frame without forming a cycle.
    void readCrossFrame(ResourceHandle resource);
    // Declares a buffer/texture written by a compute shader (storage image or
    // SSBO). Produces a GENERAL-layout compute barrier instead of an
    // attachment barrier.
    void writeStorage(ResourceHandle resource);
    // Declares a texture as a subpass input attachment (legacy render pass
    // only). Multiple calls define the subpass input order.
    void inputAttachment(ResourceHandle resource);

    void writeSwapchain();
    // Declares a multisample resolve from a multisampled color attachment into
    // a single-sample texture. The source is implicitly written as a color
    // attachment. Not compatible with setSubpasses().
    void resolve(ResourceHandle source, ResourceHandle target);
    // Resolves a multisampled depth attachment into a single-sample depth
    // texture. The source is implicitly written as the pass depth attachment.
    void resolveDepth(ResourceHandle source, ResourceHandle target,
                      DepthResolveMode mode = DepthResolveMode::Average);
    // Resolves a multisampled color attachment directly into the swapchain.
    // The pass becomes the present source.
    void resolveSwapchain(ResourceHandle source);
    // Load operation for the pass color/depth attachments. Load preserves the
    // previous contents instead of clearing them.
    void setLoadOp(LoadOp color_load_op, LoadOp depth_load_op = LoadOp::Clear);
    // Declares a multi-subpass legacy render pass. The graph pass executes
    // each subpass callback in order inside one render pass instance.
    void setSubpasses(std::vector<SubpassDesc> subpasses);
    // Records this pass on the compute queue instead of the graphics command
    // buffer. The callback should only issue compute work; the renderer waits
    // for it before the graphics submission executes.
    void setComputeQueue();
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
