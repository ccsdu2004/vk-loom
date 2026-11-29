#pragma once

#include <loom/Export.h>

#include <loom/EscapeHatch.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <span>

#include <glm/glm.hpp>

namespace loom {

struct LOOM_API Viewport {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float min_depth = 0.0f;
    float max_depth = 1.0f;
};

struct LOOM_API Rect2D {
    int32_t  x = 0;
    int32_t  y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

inline constexpr uint32_t kInstanceVertexBinding = 1;

// Optional command capabilities exposed by a backend. Callers should query
// this before using the matching sub-interface accessor.
enum class CommandCapability : uint32_t {
    None = 0,
    Compute = 1u << 0,
    IndirectDraw = 1u << 1,
    Query = 1u << 2,
    Secondary = 1u << 3,
};

constexpr CommandCapability operator|(CommandCapability lhs,
                                      CommandCapability rhs) noexcept {
    return static_cast<CommandCapability>(static_cast<uint32_t>(lhs) |
                                          static_cast<uint32_t>(rhs));
}

constexpr CommandCapability operator&(CommandCapability lhs,
                                      CommandCapability rhs) noexcept {
    return static_cast<CommandCapability>(static_cast<uint32_t>(lhs) &
                                          static_cast<uint32_t>(rhs));
}

constexpr bool hasCommandCapability(CommandCapability set,
                                    CommandCapability capability) noexcept {
    return (set & capability) != CommandCapability::None;
}

class LOOM_API ComputeCommands {
public:
    virtual ~ComputeCommands() = default;

    virtual void bindComputeMaterial(MaterialHandle material) = 0;
    virtual void dispatch(uint32_t group_count_x, uint32_t group_count_y = 1,
                          uint32_t group_count_z = 1) = 0;
};

class LOOM_API IndirectDrawCommands {
public:
    virtual ~IndirectDrawCommands() = default;

    // `stride` is the byte size of one backend indirect draw command.
    virtual void drawIndexedIndirect(BufferHandle buffer, uint64_t offset,
                                     uint32_t draw_count,
                                     uint32_t stride) = 0;
    virtual void drawIndirect(BufferHandle buffer, uint64_t offset,
                              uint32_t draw_count, uint32_t stride) = 0;
};

class LOOM_API QueryCommands {
public:
    virtual ~QueryCommands() = default;

    // resetQueryPool must be recorded outside a render pass; occlusion queries
    // may then be recorded inside a pass.
    virtual void resetQueryPool(QueryPoolHandle pool, uint32_t first = 0,
                                uint32_t count = 0) = 0;
    virtual void beginQuery(QueryPoolHandle pool, uint32_t index) = 0;
    virtual void endQuery(QueryPoolHandle pool) = 0;
};

class LOOM_API SecondaryCommands {
public:
    virtual ~SecondaryCommands() = default;

    // Only valid outside a render pass instance.
    virtual void executeCommands(RecordedCommandsHandle commands) = 0;
};

// Minimal frame-local recording interface. Backends implement this in src/;
// tests use a recording fake. Optional capabilities are exposed through the
// nullable accessors below (ADR-025).
class LOOM_API CommandBuffer {
public:
    virtual ~CommandBuffer() = default;

    virtual void bindVertexBuffer(uint32_t binding, BufferHandle buffer,
                                  uint64_t offset = 0) = 0;
    virtual void bindIndexBuffer(BufferHandle buffer, uint64_t offset = 0) = 0;
    virtual void bindInstanceBuffer(uint32_t binding, BufferHandle buffer,
                                    uint64_t offset = 0) = 0;

    // Binds the material's pipeline and descriptor sets atomically (ADR-017).
    virtual void bindMaterial(MaterialHandle material) = 0;

    // Layout-aware overload for pipelines that depend on the mesh layout.
    virtual void bindMaterial(MaterialHandle material,
                              const VertexLayout& layout) = 0;

    virtual void draw(uint32_t vertex_count, uint32_t instance_count = 1,
                      uint32_t first_vertex = 0,
                      uint32_t first_instance = 0) = 0;
    virtual void drawIndexed(uint32_t index_count, uint32_t instance_count = 1,
                             uint32_t first_index = 0, int32_t vertex_offset = 0,
                             uint32_t first_instance = 0) = 0;

    virtual void setViewport(const Viewport& viewport) = 0;
    virtual void setViewports(std::span<const Viewport> viewports) = 0;
    virtual void setScissor(const Rect2D& scissor) = 0;
    virtual void setStencilReference(uint32_t reference) = 0;
    virtual void setScissors(std::span<const Rect2D> scissors) = 0;

    virtual void debugMarkerBegin(const char* name, glm::vec4 color) = 0;
    virtual void debugMarkerEnd() = 0;

    virtual EscapeHatch escapeHatch() noexcept = 0;

    // Optional capabilities; query this before using the matching accessor.
    virtual CommandCapability capabilities() const noexcept {
        return CommandCapability::None;
    }

    // Optional capabilities; nullptr means the backend does not support them.
    virtual ComputeCommands* computeCommands() noexcept { return nullptr; }
    virtual IndirectDrawCommands* indirectDrawCommands() noexcept {
        return nullptr;
    }
    virtual QueryCommands* queryCommands() noexcept { return nullptr; }
    virtual SecondaryCommands* secondaryCommands() noexcept { return nullptr; }
};

}  // namespace loom
