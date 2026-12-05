#include <loom_ext/prototype/PrototypePipelineBuilder.h>

#include <loom/Renderer.h>

#include <glm/glm.hpp>

#include <string>
#include <utility>

#ifndef LOOM_PROTOTYPE_SHADER_DIR
#define LOOM_PROTOTYPE_SHADER_DIR "shaders"
#endif

namespace loom::prototype {
namespace {

std::string shaderPath(const char* name) {
    return std::string(LOOM_PROTOTYPE_SHADER_DIR) + "/" + name;
}

MaterialDesc presetMaterialDesc(ShadingMode mode) {
    MaterialDesc desc;
    const auto mat4_size = static_cast<std::uint32_t>(sizeof(glm::mat4));
    const auto vec4_size = static_cast<std::uint32_t>(sizeof(glm::vec4));

    switch (mode) {
        case ShadingMode::SolidColor:
            desc.vertex_shader = shaderPath("solid_color.vert.spv");
            desc.fragment_shader = shaderPath("solid_color.frag.spv");
            desc.uniform_buffers = {
                {1, mat4_size},
                {2, mat4_size},
                {3, vec4_size},
            };
            break;
        case ShadingMode::Textured:
            desc.vertex_shader = shaderPath("textured.vert.spv");
            desc.fragment_shader = shaderPath("textured.frag.spv");
            desc.uniform_buffers = {
                {1, mat4_size},
                {2, mat4_size},
            };
            desc.image_views = {{0}};
            break;
        case ShadingMode::SimplePbr:
            desc.vertex_shader = shaderPath("simple_pbr.vert.spv");
            desc.fragment_shader = shaderPath("simple_pbr.frag.spv");
            desc.uniform_buffers = {
                {1, mat4_size},
                {2, mat4_size},
                {3, vec4_size},
            };
            desc.image_views = {{0}};
            break;
    }
    return desc;
}

}  // namespace

PrototypePipelineBuilder::PrototypePipelineBuilder(Renderer& renderer) noexcept
    : renderer_(&renderer) {}

PrototypePipelineBuilder& PrototypePipelineBuilder::shading(
    ShadingMode mode) noexcept {
    shading_ = mode;
    return *this;
}

PrototypePipelineBuilder& PrototypePipelineBuilder::cull(
    CullMode mode) noexcept {
    cull_mode_ = mode;
    return *this;
}

PrototypePipelineBuilder& PrototypePipelineBuilder::depthTest(
    bool enable) noexcept {
    depth_test_ = enable;
    return *this;
}

PrototypePipelineBuilder& PrototypePipelineBuilder::depthWrite(
    bool enable) noexcept {
    depth_write_ = enable;
    return *this;
}

PrototypePipelineBuilder& PrototypePipelineBuilder::blend(
    BlendMode mode) noexcept {
    blend_mode_ = mode;
    return *this;
}

PrototypePipelineBuilder& PrototypePipelineBuilder::requiresDepth(
    bool enable) noexcept {
    requires_depth_ = enable;
    return *this;
}

Expected<MaterialOwner, Error> PrototypePipelineBuilder::build() const {
    if (renderer_ == nullptr) {
        return Error{Error::Code::InvalidState,
                     "PrototypePipelineBuilder has no renderer"};
    }
    MaterialDesc desc = presetMaterialDesc(shading_);
    desc.cull_mode = cull_mode_;
    desc.depth_test = depth_test_;
    desc.depth_write = depth_write_;
    desc.requires_depth = requires_depth_;
    desc.blend_mode = blend_mode_;
    return renderer_->createMaterial(std::move(desc));
}

}  // namespace loom::prototype
