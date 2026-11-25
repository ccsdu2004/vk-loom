#include <loom/import/Import.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include <ktx.h>

namespace loom {
namespace {

constexpr ktx_uint32_t kGlRgb = 0x1907;
constexpr ktx_uint32_t kGlRgba = 0x1908;
constexpr ktx_uint32_t kGlUnsignedByte = 0x1401;
constexpr ktx_uint32_t kGlRgb8 = 0x8051;
constexpr ktx_uint32_t kGlRgba8 = 0x8058;
constexpr ktx_uint32_t kGlSrgb8 = 0x8C41;
constexpr ktx_uint32_t kGlSrgb8Alpha8 = 0x8C43;

Expected<TextureImage, ImportError> fail(ImportErrorCode code,
                                         const std::string& text) {
    return ImportError{code, text};
}

}  // namespace

Expected<TextureImage, ImportError> importKTX(const std::string& path) {
    ktxTexture* texture = nullptr;
    const KTX_error_code created = ktxTexture_CreateFromNamedFile(
        path.c_str(), KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &texture);
    if (created != KTX_SUCCESS || texture == nullptr) {
        return fail(ImportErrorCode::FileNotFound,
                    "importKTX: cannot load '" + path + "': " +
                        ktxErrorString(created));
    }

    struct Release {
        ktxTexture* texture = nullptr;
        ~Release() {
            if (texture != nullptr) {
                ktxTexture_Destroy(texture);
            }
        }
    } release{texture};

    if (texture->isCompressed) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: compressed textures are not supported");
    }
    if (texture->numDimensions != 2) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: only 2D textures are supported");
    }
    if (texture->isCubemap || texture->baseDepth > 1) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: cubemaps and 3D textures are not supported");
    }

    TextureFormat format = TextureFormat::RGBA8_UNORM;
    bool expand_rgb = false;
    const ktx_uint32_t internal = texture->glInternalformat;
    const ktx_uint32_t base = texture->glBaseInternalformat;
    if (internal == kGlRgba8) {
        format = TextureFormat::RGBA8_UNORM;
    } else if (internal == kGlSrgb8Alpha8) {
        format = TextureFormat::RGBA8_SRGB;
    } else if (internal == kGlRgb8) {
        format = TextureFormat::RGBA8_UNORM;
        expand_rgb = true;
    } else if (internal == kGlSrgb8) {
        format = TextureFormat::RGBA8_SRGB;
        expand_rgb = true;
    } else {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: unsupported format (only RGB8/RGBA8 are "
                    "supported)");
    }
    if (texture->glType != kGlUnsignedByte) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: only 8-bit unsigned integer textures are "
                    "supported");
    }
    if (!expand_rgb && base != kGlRgba) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: RGBA textures must declare GL_RGBA");
    }
    if (expand_rgb && base != kGlRgb) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: RGB textures must declare GL_RGB");
    }

    const uint32_t width = texture->baseWidth;
    const uint32_t height = texture->baseHeight;
    const uint32_t layers =
        texture->isArray ? std::max(1u, texture->numLayers) : 1u;
    if (width == 0 || height == 0) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: texture has zero extent");
    }

    TextureImage image;
    image.desc.format = format;
    image.desc.width = width;
    image.desc.height = height;
    image.desc.mip_levels = std::max(1u, texture->numLevels);
    image.desc.array_layers = layers;
    image.pixels.resize(static_cast<size_t>(width) * height * 4u * layers);

    const ktx_size_t image_size = ktxTexture_GetImageSize(texture, 0);
    const ktx_uint32_t source_channels = expand_rgb ? 3u : 4u;
    const ktx_size_t expected_size = static_cast<ktx_size_t>(width) *
                                     height * source_channels;
    if (image_size < expected_size) {
        return fail(ImportErrorCode::ParseFailed,
                    "importKTX: base level data is truncated");
    }

    for (uint32_t layer = 0; layer < layers; ++layer) {
        ktx_size_t offset = 0;
        const KTX_error_code located = ktxTexture_GetImageOffset(
            texture, 0, layer, 0, &offset);
        if (located != KTX_SUCCESS ||
            offset + expected_size > texture->dataSize) {
            return fail(ImportErrorCode::ParseFailed,
                        "importKTX: cannot locate base level image data");
        }

        const ktx_uint8_t* source = texture->pData + offset;
        std::byte* destination =
            image.pixels.data() + static_cast<size_t>(layer) * width * height * 4u;
        if (expand_rgb) {
            for (ktx_size_t pixel = 0;
                 pixel < static_cast<ktx_size_t>(width) * height; ++pixel) {
                destination[pixel * 4 + 0] =
                    static_cast<std::byte>(source[pixel * 3 + 0]);
                destination[pixel * 4 + 1] =
                    static_cast<std::byte>(source[pixel * 3 + 1]);
                destination[pixel * 4 + 2] =
                    static_cast<std::byte>(source[pixel * 3 + 2]);
                destination[pixel * 4 + 3] = std::byte{0xFF};
            }
        } else {
            std::memcpy(destination, source,
                        static_cast<size_t>(width) * height * 4u);
        }
    }

    return image;
}

}  // namespace loom
