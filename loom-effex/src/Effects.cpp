#include <loom_ext/effex/Effects.h>

#include <span>

namespace loom::effex {

MeshData fullscreenQuad() {
    const glm::vec3 positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 1.0f},
        {1.0f, 1.0f},
        {1.0f, 0.0f},
        {0.0f, 0.0f},
    };
    MeshData mesh = mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    mesh.indices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

Expected<MeshOwner, Error> createFullscreenMesh(Renderer& renderer) {
    return renderer.createMesh(fullscreenQuad());
}

SamplerDesc linearClampSampler() {
    SamplerDesc sampler;
    sampler.min_filter = FilterMode::Linear;
    sampler.mag_filter = FilterMode::Linear;
    sampler.address_u = AddressMode::ClampToEdge;
    sampler.address_v = AddressMode::ClampToEdge;
    return sampler;
}

SamplerDesc nearestClampSampler() {
    SamplerDesc sampler;
    sampler.min_filter = FilterMode::Nearest;
    sampler.mag_filter = FilterMode::Nearest;
    sampler.mipmap_mode = MipmapMode::Nearest;
    sampler.address_u = AddressMode::ClampToEdge;
    sampler.address_v = AddressMode::ClampToEdge;
    return sampler;
}

SamplerDesc linearRepeatSampler() {
    SamplerDesc sampler;
    sampler.min_filter = FilterMode::Linear;
    sampler.mag_filter = FilterMode::Linear;
    sampler.address_u = AddressMode::Repeat;
    sampler.address_v = AddressMode::Repeat;
    return sampler;
}

Expected<FullscreenEffect, Error> FullscreenEffect::create(
    Renderer& renderer, FullscreenEffectDesc desc) {
    auto mesh = createFullscreenMesh(renderer);
    if (!mesh) {
        return mesh.error();
    }

    auto material = renderer.createMaterial(MaterialDesc{
        .vertex_shader = std::move(desc.vertex_shader),
        .fragment_shader = std::move(desc.fragment_shader),
        .uniform_buffers = std::move(desc.uniform_buffers),
        .image_views = std::move(desc.image_views),
        .requires_depth = desc.requires_depth,
        .depth_test = desc.depth_test,
        .depth_write = desc.depth_write,
        .blend_mode = desc.blend_mode,
        .cull_mode = desc.cull_mode,
    });
    if (!material) {
        return material.error();
    }

    FullscreenEffect effect;
    effect.mesh_ = std::move(*mesh);
    effect.material_ = std::move(*material);
    return effect;
}

Expected<void, Error> FullscreenEffect::setTexture(
    uint32_t binding, TextureHandle texture) {
    if (!material_) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "FullscreenEffect: material is not initialized"};
    }
    return material_.get()->setTexture(binding, texture);
}

Expected<void, Error> FullscreenEffect::setUniform(
    uint32_t binding, std::span<const std::byte> data) {
    if (!material_) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "FullscreenEffect: material is not initialized"};
    }
    return material_.get()->setUniform(binding, data);
}

void FullscreenEffect::draw(CommandBuffer& command_buffer) const {
    if (!mesh_ || !material_) {
        return;
    }
    const Mesh& mesh = *mesh_.get();
    command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
    command_buffer.bindIndexBuffer(mesh.indexBuffer());
    command_buffer.bindMaterial(material_.view(), mesh.vertexLayout());
    command_buffer.drawIndexed(static_cast<uint32_t>(mesh.indexCount()));
}

}  // namespace loom::effex
