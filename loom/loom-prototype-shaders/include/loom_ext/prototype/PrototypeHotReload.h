#pragma once

#include <loom_ext/Export.h>

#include <loom/Error.h>
#include <loom/Material.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <string>

namespace loom {
class Renderer;
}

namespace loom::prototype {

// Optional runtime shader hot-reload for prototypes. Watches one or more GLSL
// source files, recompiles them with glslangValidator when their mtime changes,
// and rebuilds the material so "edit a shader, see the result" works without a
// full rebuild. It is a convenience layer: the produced material is an ordinary
// MaterialOwner built from the supplied MaterialDesc.
struct LOOM_PROTOTYPE_API PrototypeHotReloadDesc {
    // GLSL source paths to watch and recompile. At least one must be set. Stages
    // without a source keep the base MaterialDesc's compiled .spv path.
    std::string vertex_source;
    std::string fragment_source;

    // Path to glslangValidator. Empty means auto-detect from VULKAN_SDK or PATH.
    std::string glslang_path;

    // Base material state (bindings, depth, blend, cull, precompiled stage
    // paths for stages without a source, ...). Its vertex_shader / fragment_shader
    // are replaced by freshly compiled outputs for the stages that have a source.
    MaterialDesc material;
};

class LOOM_PROTOTYPE_API PrototypeHotReloadMaterial {
public:
    enum class Status {
        Clean,          // no watched source changed
        Reloaded,       // source changed and the material was rebuilt
        CompileFailed,  // source changed but compilation/rebuild failed
    };

    PrototypeHotReloadMaterial() = default;

    // Compiles the sources, builds the initial material, and starts watching.
    static Expected<PrototypeHotReloadMaterial, Error> create(
        Renderer& renderer, PrototypeHotReloadDesc desc);

    // Recompiles changed sources and rebuilds the material. Call once per frame.
    Status poll(Renderer& renderer);

    MaterialHandle material() const noexcept { return owner_.view(); }
    MaterialOwner& owner() noexcept { return owner_; }
    const std::string& lastError() const noexcept { return last_error_; }

private:
    MaterialOwner owner_;
    MaterialDesc  desc_;
    std::string   vertex_source_;
    std::string   fragment_source_;
    std::string   output_dir_;
    std::string   glslang_;
    std::string   vertex_output_;
    std::string   fragment_output_;
    std::uint64_t vertex_mtime_ = 0;
    std::uint64_t fragment_mtime_ = 0;
    std::string   last_error_;
};

}  // namespace loom::prototype
