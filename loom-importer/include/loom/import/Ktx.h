#pragma once

#include <loom/import/Image.h>

#include <string>

namespace loom {

// Lower-level KTX entry point. Prefer importTexture() for format-agnostic
// loading. Loads an uncompressed KTX1 texture into RGBA8 base-level pixels.
// Array layers are supported; stored mip levels are ignored and regenerated
// by Renderer::createTexture(). Compressed and KTX2 files are rejected.
Expected<TextureImage, ImportError> importKTX(const std::string& path);

}  // namespace loom
