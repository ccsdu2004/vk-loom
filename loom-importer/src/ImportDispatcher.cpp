#include <loom/import/Import.h>

#include <loom/import/GltfMesh.h>
#include <loom/import/Obj.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace loom {
namespace {

constexpr std::size_t kPrefixBytes = 4096;
constexpr std::size_t kSuffixBytes = 64;

bool readPrefix(const std::string& path, std::vector<unsigned char>& bytes,
                std::size_t count) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    bytes.resize(count);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(count));
    bytes.resize(static_cast<std::size_t>(file.gcount()));
    return true;
}

bool readSuffix(const std::string& path, std::vector<unsigned char>& bytes,
                std::size_t count) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    const std::streamoff size = file.tellg();
    if (size < 0) {
        return false;
    }
    const std::size_t length =
        std::min<std::size_t>(count, static_cast<std::size_t>(size));
    bytes.resize(length);
    file.seekg(-static_cast<std::streamoff>(length), std::ios::end);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(length));
    bytes.resize(static_cast<std::size_t>(file.gcount()));
    return true;
}

std::string lowercase(std::string_view text) {
    std::string lowered;
    lowered.reserve(text.size());
    for (const char character : text) {
        lowered.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(character))));
    }
    return lowered;
}

ImportFormat formatFromExtension(std::string_view path) {
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string_view::npos) {
        return ImportFormat::Unknown;
    }
    const std::size_t separator = path.find_last_of("/\\");
    if (separator != std::string_view::npos && dot < separator) {
        return ImportFormat::Unknown;
    }

    const std::string extension = lowercase(path.substr(dot + 1));
    if (extension == "obj") {
        return ImportFormat::Obj;
    }
    if (extension == "gltf") {
        return ImportFormat::Gltf;
    }
    if (extension == "glb") {
        return ImportFormat::Glb;
    }
    if (extension == "png") {
        return ImportFormat::Png;
    }
    if (extension == "jpg" || extension == "jpeg" || extension == "jpe") {
        return ImportFormat::Jpeg;
    }
    if (extension == "bmp" || extension == "dib") {
        return ImportFormat::Bmp;
    }
    if (extension == "tga" || extension == "targa") {
        return ImportFormat::Tga;
    }
    if (extension == "ppm" || extension == "pnm" || extension == "pgm" ||
        extension == "pbm") {
        return ImportFormat::Ppm;
    }
    if (extension == "ktx" || extension == "ktx2") {
        return ImportFormat::Ktx;
    }
    return ImportFormat::Unknown;
}

bool startsWith(const std::vector<unsigned char>& bytes,
                const unsigned char* magic, std::size_t length) {
    return bytes.size() >= length &&
           std::equal(magic, magic + length, bytes.begin());
}

bool isKtxMagic(const std::vector<unsigned char>& bytes) {
    // «KTX 11» / «KTX 20»: 0xAB "KTX " then the version digits, 0xBB, CRLF,
    // SUB, LF.
    static constexpr unsigned char kKtxPrefix[] = {0xAB, 'K', 'T', 'X', ' '};
    static constexpr unsigned char kKtxSuffix[] = {0xBB, 0x0D, 0x0A,
                                                   0x1A, 0x0A};
    if (bytes.size() < 12 || !startsWith(bytes, kKtxPrefix, 5)) {
        return false;
    }
    const bool version11 = bytes[5] == '1' && bytes[6] == '1';
    const bool version20 = bytes[5] == '2' && bytes[6] == '0';
    return (version11 || version20) &&
           std::equal(kKtxSuffix, kKtxSuffix + 5, bytes.begin() + 7);
}

bool isPpmMagic(const std::vector<unsigned char>& bytes) {
    return bytes.size() >= 3 && bytes[0] == 'P' && bytes[1] >= '1' &&
           bytes[1] <= '6' && std::isspace(bytes[2]) != 0;
}

bool looksLikeTgaHeader(const std::vector<unsigned char>& bytes) {
    if (bytes.size() < 18) {
        return false;
    }
    const unsigned char color_map_type = bytes[1];
    const unsigned char image_type = bytes[2];
    if (color_map_type > 1) {
        return false;
    }
    const bool supported_type =
        image_type == 1 || image_type == 2 || image_type == 3 ||
        image_type == 9 || image_type == 10 || image_type == 11;
    if (!supported_type) {
        return false;
    }
    const uint16_t width =
        static_cast<uint16_t>(bytes[12] | (bytes[13] << 8));
    const uint16_t height =
        static_cast<uint16_t>(bytes[14] | (bytes[15] << 8));
    if (width == 0 || height == 0) {
        return false;
    }
    const unsigned char bits_per_pixel = bytes[16];
    return bits_per_pixel == 8 || bits_per_pixel == 15 ||
           bits_per_pixel == 16 || bits_per_pixel == 24 ||
           bits_per_pixel == 32;
}

bool containsBytes(const std::vector<unsigned char>& bytes,
                   std::string_view needle) {
    return std::search(bytes.begin(), bytes.end(), needle.begin(),
                       needle.end()) != bytes.end();
}

bool looksLikeGltfJson(const std::vector<unsigned char>& bytes) {
    std::size_t offset = 0;
    if (bytes.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB &&
        bytes[2] == 0xBF) {
        offset = 3;  // UTF-8 BOM
    }
    while (offset < bytes.size() &&
           std::isspace(static_cast<unsigned char>(bytes[offset])) != 0) {
        ++offset;
    }
    if (offset >= bytes.size() || bytes[offset] != '{') {
        return false;
    }
    return containsBytes(bytes, "\"asset\"") &&
           containsBytes(bytes, "\"version\"");
}

ImportFormat detectFromPrefix(const std::vector<unsigned char>& bytes) {
    static constexpr unsigned char kGlbMagic[] = {'g', 'l', 'T', 'F'};
    static constexpr unsigned char kPngMagic[] = {0x89, 'P', 'N', 'G',
                                                  0x0D, 0x0A, 0x1A, 0x0A};
    static constexpr unsigned char kJpegMagic[] = {0xFF, 0xD8, 0xFF};
    static constexpr unsigned char kBmpMagic[] = {'B', 'M'};

    if (startsWith(bytes, kGlbMagic, sizeof(kGlbMagic))) {
        return ImportFormat::Glb;
    }
    if (isKtxMagic(bytes)) {
        return ImportFormat::Ktx;
    }
    if (startsWith(bytes, kPngMagic, sizeof(kPngMagic))) {
        return ImportFormat::Png;
    }
    if (startsWith(bytes, kJpegMagic, sizeof(kJpegMagic))) {
        return ImportFormat::Jpeg;
    }
    if (startsWith(bytes, kBmpMagic, sizeof(kBmpMagic))) {
        return ImportFormat::Bmp;
    }
    if (isPpmMagic(bytes)) {
        return ImportFormat::Ppm;
    }
    if (looksLikeGltfJson(bytes)) {
        return ImportFormat::Gltf;
    }
    if (looksLikeTgaHeader(bytes)) {
        return ImportFormat::Tga;
    }
    return ImportFormat::Unknown;
}

ImportFormat detectLegacyTga(const std::string& path) {
    std::vector<unsigned char> tail;
    if (readSuffix(path, tail, kSuffixBytes) &&
        containsBytes(tail, "TRUEVISION-XFILE")) {
        return ImportFormat::Tga;
    }
    return ImportFormat::Unknown;
}

}  // namespace

ImportFormat detectImportFormat(std::string_view path) {
    const std::string file_path(path);
    std::vector<unsigned char> prefix;
    if (readPrefix(file_path, prefix, kPrefixBytes)) {
        const ImportFormat content = detectFromPrefix(prefix);
        if (content != ImportFormat::Unknown) {
            return content;
        }
        const ImportFormat tga = detectLegacyTga(file_path);
        if (tga != ImportFormat::Unknown) {
            return tga;
        }
    }
    return formatFromExtension(path);
}

Expected<MeshData, ImportError> importMesh(std::string_view path,
                                           const MeshImportOptions& options) {
    const std::string file_path(path);
    std::ifstream file(file_path, std::ios::binary);
    if (!file) {
        return ImportError{ImportErrorCode::FileNotFound,
                           "importMesh: cannot open '" + file_path + "'"};
    }
    file.close();

    const ImportFormat format = detectImportFormat(path);
    switch (format) {
        case ImportFormat::Obj: {
            ObjImportOptions obj_options;
            obj_options.triangulate = options.triangulate;
            obj_options.import_texcoords = options.import_texcoords;
            return importObj(file_path, obj_options);
        }
        case ImportFormat::Gltf:
        case ImportFormat::Glb: {
            GltfImportOptions gltf_options;
            gltf_options.import_texcoords = options.import_texcoords;
            gltf_options.apply_node_transforms =
                options.apply_node_transforms;
            return importGLTF(file_path, gltf_options);
        }
        default:
            return ImportError{
                ImportErrorCode::Unsupported,
                "importMesh: unsupported format for '" + file_path + "'"};
    }
}

}  // namespace loom
