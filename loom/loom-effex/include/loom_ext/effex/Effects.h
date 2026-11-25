#pragma once

#include <loom/CommandBuffer.h>
#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/Mesh.h>
#include <loom/Renderer.h>
#include <loom/ResourceHandle.h>

#include <loom_ext/Export.h>

#include <span>
#include <string>
#include <utility>
#include <vector>

namespace loom::effex {

// Low-level sampler presets. Prefer leaving FullscreenEffectDesc::sampler at
// its default unless an effect needs a specific filtering mode.
LOOM_EFFEX_API SamplerDesc linearClampSampler();
LOOM_EFFEX_API SamplerDesc nearestClampSampler();
LOOM_EFFEX_API SamplerDesc linearRepeatSampler();

// Low-level fullscreen geometry helper for callers that already own their
// material/pass wiring. Most effects should use FullscreenEffect instead.
LOOM_EFFEX_API MeshData fullscreenQuad();
LOOM_EFFEX_API Expected<MeshOwner, Error> createFullscreenMesh(
    Renderer& renderer);

struct FullscreenEffectDesc {
    std::string vertex_shader;
    std::string fragment_shader;
    SamplerDesc sampler = linearClampSampler();
    std::vector<UniformBufferDesc> uniform_buffers;
    std::vector<ImageViewDesc> image_views;
    bool requires_depth = false;
    bool depth_test = false;
    bool depth_write = false;
    BlendMode blend_mode = BlendMode::Opaque;
    CullMode cull_mode = CullMode::None;
};

// Owns the fullscreen mesh + material for one screen-space effect. Callers
// only bind textures/uniforms and draw; pipeline and geometry details stay
// behind this interface.
class LOOM_EFFEX_API FullscreenEffect {
public:
    FullscreenEffect() = default;

    static Expected<FullscreenEffect, Error> create(
        Renderer& renderer, FullscreenEffectDesc desc);

    Expected<void, Error> setTexture(uint32_t binding,
                                     TextureHandle texture);
    Expected<void, Error> setUniform(
        uint32_t binding, std::span<const std::byte> data);

    template <typename T>
    Expected<void, Error> setUniform(uint32_t binding, const T& value) {
        const std::span<const T> data(&value, 1);
        return setUniform(binding, std::as_bytes(data));
    }

    void draw(CommandBuffer& command_buffer) const;
    explicit operator bool() const noexcept {
        return static_cast<bool>(mesh_) && static_cast<bool>(material_);
    }

private:
    MeshOwner mesh_;
    MaterialOwner material_;
};

}  // namespace loom::effex
