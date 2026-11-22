#pragma once

#include <loom/import/ImportError.h>
#include <loom/ResourceDesc.h>

#include <cstddef>
#include <string>
#include <vector>

namespace loom {

struct TextureImage {
    TextureDesc            desc;
    std::vector<std::byte> pixels;  // RGBA8, tightly packed
};

// Loads an image file (PNG/JPG/BMP/PPM/...) into RGBA8 pixels suitable for
// Renderer::createTexture(). The output format is RGBA8_SRGB. KTX content is
// detected automatically and dispatched to importKTX(), which preserves the
// KTX format, mip count, and array layers.
Expected<TextureImage, ImportError> importTexture(const std::string& path);

}  // namespace loom
