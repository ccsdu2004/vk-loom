#pragma once

#include <loom/Loom.h>

#include <loom_ext/Export.h>

#include <span>

namespace loom::effex {

LOOM_EFFEX_API inline MeshData fullscreenQuad() {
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

LOOM_EFFEX_API inline Expected<MeshOwner, Error> createFullscreenMesh(Renderer& renderer) {
    return renderer.createMesh(fullscreenQuad());
}

LOOM_EFFEX_API inline SamplerDesc linearClampSampler() {
    SamplerDesc sampler;
    sampler.min_filter = FilterMode::Linear;
    sampler.mag_filter = FilterMode::Linear;
    sampler.address_u = AddressMode::ClampToEdge;
    sampler.address_v = AddressMode::ClampToEdge;
    return sampler;
}

LOOM_EFFEX_API inline SamplerDesc nearestClampSampler() {
    SamplerDesc sampler;
    sampler.min_filter = FilterMode::Nearest;
    sampler.mag_filter = FilterMode::Nearest;
    sampler.mipmap_mode = MipmapMode::Nearest;
    sampler.address_u = AddressMode::ClampToEdge;
    sampler.address_v = AddressMode::ClampToEdge;
    return sampler;
}

LOOM_EFFEX_API inline SamplerDesc linearRepeatSampler() {
    SamplerDesc sampler;
    sampler.min_filter = FilterMode::Linear;
    sampler.mag_filter = FilterMode::Linear;
    sampler.address_u = AddressMode::Repeat;
    sampler.address_v = AddressMode::Repeat;
    return sampler;
}

}  // namespace loom::effex
