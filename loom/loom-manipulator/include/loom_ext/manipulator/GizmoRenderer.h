#pragma once

#include <loom/Error.h>
#include <loom_ext/Export.h>
#include <loom_ext/manipulator/GizmoGeometry.h>

#include <cstdint>
#include <memory>
#include <string>

namespace loom {
class Camera;
class CommandBuffer;
class Renderer;
}  // namespace loom

namespace loom::manipulator {

struct LOOM_MANIPULATOR_API GizmoRendererOptions {
    std::string shader_dir;
    std::string vertex_shader = "gizmo.vert.spv";
    std::string fragment_shader = "gizmo.frag.spv";
    uint32_t    max_vertices = 65536;
    float       thickness = 0.025f;
};

// Expands GizmoGeometry lines into camera-facing quads and draws them with a
// small unlit material. Call update() after the camera is finalized.
class LOOM_MANIPULATOR_API GizmoRenderer {
public:
    GizmoRenderer();
    ~GizmoRenderer();
    GizmoRenderer(GizmoRenderer&&) noexcept;
    GizmoRenderer& operator=(GizmoRenderer&&) noexcept;
    GizmoRenderer(const GizmoRenderer&) = delete;
    GizmoRenderer& operator=(const GizmoRenderer&) = delete;

    static loom::Expected<GizmoRenderer, loom::Error> create(
        loom::Renderer& renderer,
        const GizmoRendererOptions& options = {});

    loom::Expected<void, loom::Error> update(
        loom::Renderer& renderer, const loom::Camera& camera,
        const GizmoGeometry& geometry);

    void draw(loom::CommandBuffer& command_buffer) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::manipulator

