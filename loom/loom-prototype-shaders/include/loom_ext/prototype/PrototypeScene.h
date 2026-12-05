#pragma once

#include <loom_ext/Export.h>

#include <loom/Error.h>
#include <loom/ResourceHandle.h>

#include <loom_ext/prototype/PrototypePipelineBuilder.h>

#include <glm/glm.hpp>

#include <string>

namespace loom {
class Renderer;
}

namespace loom::prototype {

// A ready-to-draw bundle: an uploaded mesh, a preset material, and an optional
// sampler texture (bound to binding 0 when present). The explicit ownership
// handles remain public, so a caller can drop back to the low-level API at any
// time.
struct LOOM_PROTOTYPE_API PrototypeScene {
    MeshOwner     mesh;
    MaterialOwner material;
    TextureOwner  texture;

    bool hasMaterial() const noexcept { return static_cast<bool>(material); }
    bool hasTexture() const noexcept { return static_cast<bool>(texture); }

    // Per-frame helpers that write the conventional material uniforms.
    Expected<void, Error> setWorld(const glm::mat4& world);
    Expected<void, Error> setViewProjection(const glm::mat4& view_projection);

    // One-call import: loads `mesh_path` (OBJ / glTF / GLB, auto-detected),
    // builds a preset material, and (when `texture_path` is non-empty) uploads
    // and binds an image texture. Returns everything needed to render.
    static Expected<PrototypeScene, Error> loadFromFile(
        Renderer& renderer, const std::string& mesh_path,
        const std::string& texture_path = {},
        ShadingMode shading = ShadingMode::Textured);
};

}  // namespace loom::prototype
