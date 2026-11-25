#include <loom_ext/manipulator/GizmoRenderer.h>

#include <loom/Camera.h>
#include <loom/CommandBuffer.h>
#include <loom/Material.h>
#include <loom/Renderer.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace loom::manipulator {
namespace {

struct GizmoVertex {
    glm::vec3 position;
    glm::vec4 color;
};

std::string shaderPath(const GizmoRendererOptions& options,
                       const std::string& shader) {
    if (options.shader_dir.empty()) {
        return shader;
    }
    const char last = options.shader_dir.back();
    if (last == '/' || last == '\\') {
        return options.shader_dir + shader;
    }
    return options.shader_dir + "/" + shader;
}

}  // namespace

struct GizmoRenderer::Impl {
    loom::BufferOwner buffer;
    loom::MaterialOwner material;
    loom::VertexLayout layout;
    GizmoRendererOptions options;
    std::vector<GizmoVertex> vertices;
    uint32_t vertex_count = 0;
};

GizmoRenderer::GizmoRenderer() = default;
GizmoRenderer::~GizmoRenderer() = default;
GizmoRenderer::GizmoRenderer(GizmoRenderer&&) noexcept = default;
GizmoRenderer& GizmoRenderer::operator=(GizmoRenderer&&) noexcept = default;

Expected<GizmoRenderer, Error> GizmoRenderer::create(
    loom::Renderer& renderer, const GizmoRendererOptions& options) {
    if (options.max_vertices < 6) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "GizmoRenderer max_vertices must be at least 6"};
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shaderPath(options, options.vertex_shader),
        .fragment_shader = shaderPath(options, options.fragment_shader),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .depth_test = false,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        return material.error();
    }

    auto buffer = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = options.max_vertices * sizeof(GizmoVertex)});
    if (!buffer) {
        return buffer.error();
    }

    GizmoRenderer result;
    result.impl_ = std::make_unique<Impl>();
    result.impl_->buffer = std::move(*buffer);
    result.impl_->material = std::move(*material);
    result.impl_->options = options;
    result.impl_->layout = loom::VertexLayout{
        .stride = static_cast<uint32_t>(sizeof(GizmoVertex)),
        .attributes =
            {
                {0, loom::VertexFormat::FLOAT3,
                 static_cast<uint32_t>(offsetof(GizmoVertex, position))},
                {1, loom::VertexFormat::FLOAT4,
                 static_cast<uint32_t>(offsetof(GizmoVertex, color))},
            },
    };
    result.impl_->vertices.reserve(options.max_vertices);
    return result;
}

Expected<void, Error> GizmoRenderer::update(
    loom::Renderer& renderer, const loom::Camera& camera,
    const GizmoGeometry& geometry) {
    if (!impl_) {
        return Error{Error::Code::InvalidState,
                     "GizmoRenderer is not initialized"};
    }

    const glm::mat4 view_projection = camera.viewProjection();
    const std::span<const glm::mat4> view_projection_data(&view_projection, 1);
    if (auto written = impl_->material->setUniform(
            1, std::as_bytes(view_projection_data));
        !written) {
        return written.error();
    }

    const glm::mat4 view = camera.view();
    const glm::vec3 camera_right(view[0][0], view[0][1], view[0][2]);
    const glm::vec3 camera_forward(-view[2][0], -view[2][1], -view[2][2]);
    const float half_width = std::max(0.0001f, impl_->options.thickness) * 0.5f;

    impl_->vertices.clear();
    const size_t max_lines = impl_->options.max_vertices / 6;
    for (const GizmoLine& line : geometry.lines) {
        if (impl_->vertices.size() / 6 >= max_lines) {
            break;
        }
        const glm::vec3 start = line.start;
        const glm::vec3 end = line.end;
        const glm::vec3 direction = end - start;
        if (glm::length(direction) < 1e-6f) {
            continue;
        }
        glm::vec3 side = glm::cross(glm::normalize(direction), camera_forward);
        if (glm::length(side) < 1e-4f) {
            side = camera_right;
        }
        side = glm::normalize(side) * half_width;
        const glm::vec3 p0 = start - side;
        const glm::vec3 p1 = start + side;
        const glm::vec3 p2 = end + side;
        const glm::vec3 p3 = end - side;
        impl_->vertices.push_back({p0, line.color});
        impl_->vertices.push_back({p1, line.color});
        impl_->vertices.push_back({p2, line.color});
        impl_->vertices.push_back({p0, line.color});
        impl_->vertices.push_back({p2, line.color});
        impl_->vertices.push_back({p3, line.color});
    }
    impl_->vertex_count = static_cast<uint32_t>(impl_->vertices.size());
    if (impl_->vertex_count == 0) {
        return {};
    }

    const std::span<const GizmoVertex> data(impl_->vertices);
    return renderer.updateBuffer(impl_->buffer.view(), std::as_bytes(data));
}

void GizmoRenderer::draw(loom::CommandBuffer& command_buffer) const {
    if (!impl_ || impl_->vertex_count == 0) {
        return;
    }
    command_buffer.bindVertexBuffer(0, impl_->buffer.view());
    command_buffer.bindMaterial(impl_->material.view(), impl_->layout);
    command_buffer.draw(impl_->vertex_count);
}

}  // namespace loom::manipulator

