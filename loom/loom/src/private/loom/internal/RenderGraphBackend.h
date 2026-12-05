#pragma once

#include <loom/CommandBuffer.h>
#include <loom/PassBuilder.h>

#include <cstdint>
#include <span>
#include <vector>

namespace loom::detail {

enum class GraphResourceUsage : uint8_t {
    Undefined,
    Sampled,
    ColorAttachment,
    DepthAttachment,
    ShaderRead,
    InputAttachment,
    ShaderWrite,
    // Shader storage access that both reads and writes (readWrite()).
    ShaderReadWrite,
    TransferSrc,
    TransferDst,
    Present,
};

struct SubpassBeginInfo {
    bool                     swapchain = false;
    std::vector<const void*> colors;
    std::vector<const void*> inputs;
    // Optional per-subpass MSAA resolve targets (single-sample).
    const void*              resolve_color = nullptr;
    const void*              resolve_depth = nullptr;
    DepthResolveMode         depth_resolve_mode = DepthResolveMode::Average;
    LoadOp                   color_load_op = LoadOp::Clear;
    LoadOp                   depth_load_op = LoadOp::Clear;
};

// Optional multisample resolve for a single-color pass. `source` is the
// multisampled color attachment; `target` is a single-sample texture or the
// swapchain when `swapchain` is true.
struct PassResolveInfo {
    const void* source = nullptr;
    const void* target = nullptr;
    bool        swapchain = false;
    bool        average = true;

    const void* depth_source = nullptr;
    const void* depth_target = nullptr;
    DepthResolveMode depth_mode = DepthResolveMode::Average;
};

class RenderGraphBackend {
public:
    virtual ~RenderGraphBackend() = default;

    virtual bool createTexture(const void* token, const TextureDesc& desc) = 0;
    virtual bool createDepth(const void* token, const DepthDesc& desc) = 0;
    virtual bool createBuffer(const void* token, const BufferDesc& desc) = 0;
    // Registers a caller-owned resource without taking ownership.
    virtual bool importTexture(const void* token) {
        (void)token;
        return false;
    }
    virtual bool importBuffer(const void* token) {
        (void)token;
        return false;
    }
    virtual void destroyTexture(const void* token) noexcept = 0;
    virtual void destroyBuffer(const void* token) noexcept = 0;

    virtual void transition(CommandBuffer& command_buffer, const void* token,
                            bool is_buffer, GraphResourceUsage from,
                            GraphResourceUsage to) = 0;

    // Current tracked usage for a graph resource. planBarriers() uses this as
    // the starting state so the exported plan matches the backend.
    virtual GraphResourceUsage lastUsage(const void* token,
                                         bool is_buffer) const {
        (void)token;
        (void)is_buffer;
        return GraphResourceUsage::Undefined;
    }

    virtual bool beginPass(CommandBuffer& command_buffer, bool swapchain,
                           const void* color, const void* depth,
                           std::span<const void*> input_attachments = {},
                           LoadOp color_load_op = LoadOp::Clear,
                           LoadOp depth_load_op = LoadOp::Clear,
                           const PassResolveInfo* resolve = nullptr) {
        (void)command_buffer;
        (void)swapchain;
        (void)color;
        (void)depth;
        (void)input_attachments;
        (void)color_load_op;
        (void)depth_load_op;
        (void)resolve;
        return false;
    }

    virtual bool beginMultiPass(
        CommandBuffer& command_buffer,
        std::span<const SubpassBeginInfo> subpasses, const void* depth) {
        (void)command_buffer;
        (void)subpasses;
        (void)depth;
        return false;
    }

    virtual void nextSubpass(CommandBuffer& command_buffer) {
        (void)command_buffer;
    }

    virtual void endPass(CommandBuffer& command_buffer) {
        (void)command_buffer;
    }

    virtual void preparePresent(CommandBuffer& command_buffer,
                                uint32_t image_index) {
        (void)command_buffer;
        (void)image_index;
    }

    virtual void onSwapchainRecreated() {}
    virtual void setFrameImage(uint32_t image_index) { (void)image_index; }
};

}  // namespace loom::detail
