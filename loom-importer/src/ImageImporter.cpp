#include <loom/import/Image.h>

#include <loom/import/Import.h>
#include <loom/import/Ktx.h>

#include <stb_image.h>

#include <fstream>
#include <span>
#include <string>
#include <utility>

namespace loom {

Expected<TextureImage, ImportError> importTexture(const std::string& path) {
    if (detectImportFormat(path) == ImportFormat::Ktx) {
        return importKTX(path);
    }

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::TextureFileNotFound,
                     "importTexture: cannot open '" + path + "'"};
    }
    file.close();

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* decoded =
        stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (decoded == nullptr || width <= 0 || height <= 0) {
        if (decoded != nullptr) {
            stbi_image_free(decoded);
        }
        return Error{Error::Code::TextureImportFailed,
                     "importTexture: failed to decode '" + path + "'"};
    }

    TextureImage image;
    image.desc.format = TextureFormat::RGBA8_SRGB;
    image.desc.width = static_cast<uint32_t>(width);
    image.desc.height = static_cast<uint32_t>(height);
    image.desc.mip_levels = 1;
    image.desc.array_layers = 1;

    const size_t pixel_count = static_cast<size_t>(width) * height * 4u;
    const auto* bytes = reinterpret_cast<const std::byte*>(decoded);
    image.pixels.assign(bytes, bytes + pixel_count);
    stbi_image_free(decoded);

    return image;
}

}  // namespace loom
