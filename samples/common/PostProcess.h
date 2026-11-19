#pragma once

#include <loom_ext/effex/PostProcess.h>

#include <loom/LoomImport.h>

#include <span>
#include <string>

namespace loom::samples {

using loom::effex::createFullscreenMesh;
using loom::effex::fullscreenQuad;
using loom::effex::linearClampSampler;
using loom::effex::linearRepeatSampler;
using loom::effex::nearestClampSampler;

inline Expected<TextureOwner, Error> loadTexture(
    Renderer& renderer, const std::string& path) {
    auto image = importTexture(path);
    if (!image) {
        return image.error().toError();
    }
    return renderer.createTexture(
        image->desc, std::span<const std::byte>(image->pixels));
}

}  // namespace loom::samples
