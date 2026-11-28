#pragma once

#include <loom/Export.h>

#include <cstddef>
#include <cstdint>

namespace loom {

enum class TextureFormat : uint8_t {
    RGBA8_UNORM,
    RGBA8_SRGB,
    RGBA16_FLOAT,
    RGBA32_FLOAT,
    R8_UNORM,
    RG8_UNORM,
    BGRA8_UNORM,
    BGRA8_SRGB,
    R16_FLOAT,
    RG16_FLOAT,
};

struct LOOM_API TextureDesc {
    TextureFormat format = TextureFormat::RGBA8_UNORM;
    uint32_t      width = 0;
    uint32_t      height = 0;
    uint32_t      mip_levels = 1;
    uint32_t      array_layers = 1;
    // Adds VK_IMAGE_USAGE_STORAGE_BIT so the texture can be bound through
    // MaterialDesc::storage_images.
    bool          storage_image = false;
};

enum class DepthFormat : uint8_t {
    D32,
    D24S8,
    D32S8,
};

struct LOOM_API DepthDesc {
    DepthFormat format = DepthFormat::D32;
    uint32_t    width = 0;
    uint32_t    height = 0;
};

struct LOOM_API BufferDesc {
    size_t   size_bytes = 0;
    uint32_t usage_flags = 0;
};

}  // namespace loom
