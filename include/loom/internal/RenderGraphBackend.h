#pragma once

#include <loom/CommandBuffer.h>
#include <loom/PassBuilder.h>

#include <cstdint>
#include <span>

namespace loom::detail {

enum class GraphResourceUsage : uint8_t {
    Undefined,
    Sampled,
    ColorAttachment,
    DepthAttachment,
    ShaderRead,
    InputAttachment,
    ShaderWrite,
    TransferSrc,
    TransferDst,
    Present,
};

class RenderGraphBackend {
public:
    virtual ~RenderGraphBackend() = default;

    virtual bool createTexture(const void* token, const TextureDesc& desc) = 0;
    virtual bool createDepth(const void* token, const DepthDesc& desc) = 0;
    virtual bool createBuffer(const void* token, const BufferDesc& desc) = 0;
    virtual void destroyTexture(const void* token) noexcept = 0;
    virtual void destroyBuffer(const void* token) noexcept = 0;

    virtual void transition(CommandBuffer& command_buffer, const void* token,
                            bool is_buffer, GraphResourceUsage from,
                            GraphResourceUsage to) = 0;

    virtual bool beginPass(CommandBuffer& command_buffer, bool swapchain,
                           const void* color, const void* depth,
                           std::span<const void*> input_attachments = {}) {
        (void)command_buffer;
        (void)swapchain;
        (void)color;
        (void)depth;
        (void)input_attachments;
        return false;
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
