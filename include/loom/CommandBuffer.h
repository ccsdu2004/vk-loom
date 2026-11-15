#pragma once

#include <loom/EscapeHatch.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <span>

#include <glm/glm.hpp>

namespace loom {

struct Viewport {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float min_depth = 0.0f;
    float max_depth = 1.0f;
};

struct Rect2D {
    int32_t  x = 0;
    int32_t  y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

// Minimal frame-local recording interface. Backends implement this in src/;
// tests use a recording fake. No state tracking happens here.
class CommandBuffer {
public:
    virtual ~CommandBuffer() = default;

    virtual void bindVertexBuffer(uint32_t binding, BufferHandle buffer,
                                  uint64_t offset = 0) = 0;
    virtual void bindIndexBuffer(BufferHandle buffer, uint64_t offset = 0) = 0;
    // Binds the per-instance stream to vertex binding 1.
    virtual void bindInstanceBuffer(BufferHandle buffer, uint64_t offset = 0) {
        if (buffer) {
            bindVertexBuffer(1, buffer, offset);
        }
    }

    // Binds the material's pipeline and descriptor sets atomically (ADR-017).
    virtual void bindMaterial(MaterialHandle material) = 0;

    // Layout-aware overload for pipelines that depend on the mesh layout.
    virtual void bindMaterial(MaterialHandle material,
                              const VertexLayout& layout) {
        (void)layout;
        bindMaterial(material);
    }

    // Binds a compute material (MaterialDesc::compute_shader) and records
    // compute dispatches. No render pass needs to be active.
    virtual void bindComputeMaterial(MaterialHandle material) {
        (void)material;
    }
    virtual void dispatch(uint32_t group_count_x, uint32_t group_count_y = 1,
                          uint32_t group_count_z = 1) {
        (void)group_count_x;
        (void)group_count_y;
        (void)group_count_z;
    }

    virtual void draw(uint32_t vertex_count, uint32_t instance_count = 1,
                      uint32_t first_vertex = 0,
                      uint32_t first_instance = 0) = 0;
    virtual void drawIndexed(uint32_t index_count, uint32_t instance_count = 1,
                             uint32_t first_index = 0, int32_t vertex_offset = 0,
                             uint32_t first_instance = 0) = 0;

    // Records indexed draws from a GPU-written indirect command buffer.
    // `stride` is the byte size of one VkDrawIndexedIndirectCommand.
    virtual void drawIndexedIndirect(BufferHandle buffer, uint64_t offset = 0,
                                     uint32_t draw_count = 1,
                                     uint32_t stride = 20) {
        (void)buffer;
        (void)offset;
        (void)draw_count;
        (void)stride;
    }

    // Records non-indexed draws from a GPU-written indirect command buffer.
    // `stride` is the byte size of one VkDrawIndirectCommand (16 or larger).
    virtual void drawIndirect(BufferHandle buffer, uint64_t offset = 0,
                              uint32_t draw_count = 1,
                              uint32_t stride = 16) {
        (void)buffer;
        (void)offset;
        (void)draw_count;
        (void)stride;
    }

    // Executes a previously recorded secondary command buffer. Only valid
    // outside a render pass instance.
    virtual void executeCommands(RecordedCommandsHandle commands) {
        (void)commands;
    }

    // Query recording. resetQueryPool must be recorded outside a render pass;
    // occlusion queries may then be recorded inside a pass.
    virtual void resetQueryPool(QueryPoolHandle pool, uint32_t first = 0,
                                uint32_t count = 0) {
        (void)pool;
        (void)first;
        (void)count;
    }
    virtual void beginQuery(QueryPoolHandle pool, uint32_t index) {
        (void)pool;
        (void)index;
    }
    virtual void endQuery(QueryPoolHandle pool) { (void)pool; }

    virtual void setViewport(const Viewport& viewport) = 0;
    // Sets several viewports at once for materials with viewport_count > 1.
    virtual void setViewports(std::span<const Viewport> viewports) {
        if (!viewports.empty()) {
            setViewport(viewports.front());
        }
    }
    virtual void setScissor(const Rect2D& scissor) = 0;
    // Sets several scissors at once for materials with viewport_count > 1.
    virtual void setScissors(std::span<const Rect2D> scissors) {
        if (!scissors.empty()) {
            setScissor(scissors.front());
        }
    }

    virtual void debugMarkerBegin(const char* name, glm::vec4 color) = 0;
    virtual void debugMarkerEnd() = 0;

    virtual EscapeHatch escapeHatch() noexcept = 0;
};

}  // namespace loom
