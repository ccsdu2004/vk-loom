#pragma once

#include <loom_ext/Export.h>

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/ResourceHandle.h>

#include <cstdint>

namespace loom {
class Renderer;
}

namespace loom::prototype {

// Preset shading programs shipped as prebuilt SPIR-V. Each mode uses the
// conventional set 0 bindings shared with the rest of Loom:
//   binding 0: albedo combined image sampler (Textured / SimplePbr)
//   binding 1: world transform (mat4)
//   binding 2: camera view-projection (mat4)
//   binding 3: material params (vec4) — SolidColor: rgb color; SimplePbr:
//              x = metallic, y = roughness
enum class ShadingMode : std::uint8_t {
    SolidColor,
    Textured,
    SimplePbr,
};

// Lightweight builder that assembles a preset MaterialDesc (plus its compiled
// SPIR-V) so a prototype can render without hand-writing shader paths or the
// full descriptor declaration. The produced material is a normal MaterialOwner;
// callers still drive the explicit material API for per-frame uniforms:
//   material->setUniform(1, world);
//   material->setUniform(2, view_projection);
// Textured / SimplePbr additionally need an albedo texture at binding 0.
class LOOM_PROTOTYPE_API PrototypePipelineBuilder {
public:
    explicit PrototypePipelineBuilder(Renderer& renderer) noexcept;

    PrototypePipelineBuilder& shading(ShadingMode mode) noexcept;
    PrototypePipelineBuilder& cull(CullMode mode) noexcept;
    PrototypePipelineBuilder& depthTest(bool enable) noexcept;
    PrototypePipelineBuilder& depthWrite(bool enable) noexcept;
    PrototypePipelineBuilder& blend(BlendMode mode) noexcept;
    // Whether the pass must provide a depth attachment. Defaults to depthTest.
    PrototypePipelineBuilder& requiresDepth(bool enable) noexcept;

    ShadingMode shadingMode() const noexcept { return shading_; }

    Expected<MaterialOwner, Error> build() const;

private:
    Renderer*   renderer_;
    ShadingMode shading_       = ShadingMode::SolidColor;
    CullMode    cull_mode_     = CullMode::Back;
    bool        depth_test_    = true;
    bool        depth_write_   = true;
    bool        requires_depth_ = true;
    BlendMode   blend_mode_    = BlendMode::Opaque;
};

}  // namespace loom::prototype
