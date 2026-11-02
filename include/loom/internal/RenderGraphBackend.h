#pragma once

#include <loom/CommandBuffer.h>
#include <loom/PassBuilder.h>

#include <cstdint>

namespace loom::detail {

enum class GraphResourceUsage : uint8_t {
    Undefined,
    Sampled,
    ColorAttachment,
    DepthAttachment,
    ShaderRead,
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
};

}  // namespace loom::detail
