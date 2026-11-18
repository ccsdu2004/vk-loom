#pragma once

#include <loom/Loom.h>

#include <loom_ext/Export.h>

namespace loom::effex {

LOOM_EFFEX_API MeshData fullscreenQuad();

LOOM_EFFEX_API Expected<MeshOwner, Error> createFullscreenMesh(
    Renderer& renderer);

LOOM_EFFEX_API SamplerDesc linearClampSampler();

LOOM_EFFEX_API SamplerDesc nearestClampSampler();

LOOM_EFFEX_API SamplerDesc linearRepeatSampler();

}  // namespace loom::effex
