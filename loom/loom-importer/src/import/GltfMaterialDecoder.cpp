#include "GltfMaterialDecoder.h"

#include <filesystem>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <stb_image.h>
#include <tiny_gltf.h>

namespace loom::detail::gltf {
namespace {

GltfTextureInfo textureInfoFrom(const tinygltf::TextureInfo& info) {
    GltfTextureInfo result;
    result.texture = info.index;
    result.texcoord = info.texCoord;
    return result;
}

GltfTextureInfo textureInfoFrom(const tinygltf::NormalTextureInfo& info) {
    GltfTextureInfo result;
    result.texture = info.index;
    result.texcoord = info.texCoord;
    result.scale = static_cast<float>(info.scale);
    return result;
}

GltfTextureInfo textureInfoFrom(const tinygltf::OcclusionTextureInfo& info) {
    GltfTextureInfo result;
    result.texture = info.index;
    result.texcoord = info.texCoord;
    result.scale = static_cast<float>(info.strength);
    return result;
}

glm::vec4 valueVec4(const tinygltf::Value& value, const glm::vec4& fallback) {
    if (!value.IsArray() || value.ArrayLen() < 4) {
        return fallback;
    }
    return glm::vec4(
        static_cast<float>(value.Get(0).Get<double>()),
        static_cast<float>(value.Get(1).Get<double>()),
        static_cast<float>(value.Get(2).Get<double>()),
        static_cast<float>(value.Get(3).Get<double>()));
}

glm::vec3 valueVec3(const tinygltf::Value& value, const glm::vec3& fallback) {
    if (!value.IsArray() || value.ArrayLen() < 3) {
        return fallback;
    }
    return glm::vec3(
        static_cast<float>(value.Get(0).Get<double>()),
        static_cast<float>(value.Get(1).Get<double>()),
        static_cast<float>(value.Get(2).Get<double>()));
}

GltfTextureInfo extensionTextureInfo(const tinygltf::Value& object,
                                     const char* name) {
    if (!object.IsObject() || !object.Has(name)) {
        return {};
    }
    const tinygltf::Value& value = object.Get(name);
    if (!value.IsObject() || !value.Has("index")) {
        return {};
    }
    GltfTextureInfo result;
    result.texture = value.Get("index").Get<int>();
    if (value.Has("texCoord")) {
        result.texcoord = value.Get("texCoord").Get<int>();
    }
    return result;
}

Expected<std::vector<std::byte>, Error> decodeBase64(
    const std::string& text) {
    const auto value = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') {
            return c - 'A';
        }
        if (c >= 'a' && c <= 'z') {
            return c - 'a' + 26;
        }
        if (c >= '0' && c <= '9') {
            return c - '0' + 52;
        }
        if (c == '+') {
            return 62;
        }
        if (c == '/') {
            return 63;
        }
        return -1;
    };

    std::vector<std::byte> output;
    output.reserve(text.size() * 3 / 4);
    uint32_t accumulator = 0;
    int bits = 0;
    for (unsigned char c : text) {
        if (c == '=') {
            break;
        }
        const int decoded = value(c);
        if (decoded < 0) {
            if (c == '\n' || c == '\r' || c == ' ' || c == '\t') {
                continue;
            }
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: invalid base64 image data"};
        }
        accumulator = (accumulator << 6) | static_cast<uint32_t>(decoded);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            output.push_back(static_cast<std::byte>(
                (accumulator >> bits) & 0xFFu));
        }
    }
    return output;
}

}  // namespace

GltfMaterial convertMaterial(const tinygltf::Material& source) {
    GltfMaterial material;
    material.name = source.name;

    const tinygltf::PbrMetallicRoughness& pbr =
        source.pbrMetallicRoughness;
    if (pbr.baseColorFactor.size() >= 4) {
        material.base_color_factor = glm::vec4(
            static_cast<float>(pbr.baseColorFactor[0]),
            static_cast<float>(pbr.baseColorFactor[1]),
            static_cast<float>(pbr.baseColorFactor[2]),
            static_cast<float>(pbr.baseColorFactor[3]));
    }
    material.metallic_factor =
        static_cast<float>(pbr.metallicFactor);
    material.roughness_factor =
        static_cast<float>(pbr.roughnessFactor);
    material.base_color_texture = textureInfoFrom(pbr.baseColorTexture);
    material.metallic_roughness_texture =
        textureInfoFrom(pbr.metallicRoughnessTexture);

    if (source.emissiveFactor.size() >= 3) {
        material.emissive_factor = glm::vec3(
            static_cast<float>(source.emissiveFactor[0]),
            static_cast<float>(source.emissiveFactor[1]),
            static_cast<float>(source.emissiveFactor[2]));
    }
    material.normal_texture = textureInfoFrom(source.normalTexture);
    material.occlusion_texture = textureInfoFrom(source.occlusionTexture);
    material.emissive_texture = textureInfoFrom(source.emissiveTexture);

    material.double_sided = source.doubleSided;
    material.alpha_cutoff = static_cast<float>(source.alphaCutoff);
    if (source.alphaMode == "MASK") {
        material.alpha_mode = GltfAlphaMode::Mask;
    } else if (source.alphaMode == "BLEND") {
        material.alpha_mode = GltfAlphaMode::Blend;
    }

    const auto extension = source.extensions.find(
        "KHR_materials_pbrSpecularGlossiness");
    if (extension != source.extensions.end() &&
        extension->second.IsObject()) {
        const tinygltf::Value& value = extension->second;
        if (value.Has("diffuseFactor")) {
            material.diffuse_factor =
                valueVec4(value.Get("diffuseFactor"),
                          material.diffuse_factor);
        }
        if (value.Has("specularFactor")) {
            material.specular_factor =
                valueVec3(value.Get("specularFactor"),
                          material.specular_factor);
        }
        if (value.Has("glossinessFactor")) {
            material.glossiness_factor = static_cast<float>(
                value.Get("glossinessFactor").Get<double>());
        }
        material.diffuse_texture =
            extensionTextureInfo(value, "diffuseTexture");
        material.specular_glossiness_texture =
            extensionTextureInfo(value, "specularGlossinessTexture");
    }

    return material;
}

SamplerDesc convertSampler(const tinygltf::Sampler& source) {
    SamplerDesc sampler;
    sampler.mag_filter =
        source.magFilter == TINYGLTF_TEXTURE_FILTER_NEAREST
            ? FilterMode::Nearest
            : FilterMode::Linear;

    switch (source.minFilter) {
        case TINYGLTF_TEXTURE_FILTER_NEAREST:
            sampler.min_filter = FilterMode::Nearest;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_LINEAR:
            sampler.min_filter = FilterMode::Linear;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_NEAREST_MIPMAP_NEAREST:
            sampler.min_filter = FilterMode::Nearest;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_LINEAR_MIPMAP_NEAREST:
            sampler.min_filter = FilterMode::Linear;
            sampler.mipmap_mode = MipmapMode::Nearest;
            break;
        case TINYGLTF_TEXTURE_FILTER_NEAREST_MIPMAP_LINEAR:
            sampler.min_filter = FilterMode::Nearest;
            sampler.mipmap_mode = MipmapMode::Linear;
            break;
        case TINYGLTF_TEXTURE_FILTER_LINEAR_MIPMAP_LINEAR:
        default:
            sampler.min_filter = FilterMode::Linear;
            sampler.mipmap_mode = MipmapMode::Linear;
            break;
    }

    const auto addressMode = [](int wrap) {
        switch (wrap) {
            case TINYGLTF_TEXTURE_WRAP_CLAMP_TO_EDGE:
                return AddressMode::ClampToEdge;
            case TINYGLTF_TEXTURE_WRAP_MIRRORED_REPEAT:
                return AddressMode::MirroredRepeat;
            default:
                return AddressMode::Repeat;
        }
    };
    sampler.address_u = addressMode(source.wrapS);
    sampler.address_v = addressMode(source.wrapT);
    sampler.address_w = AddressMode::Repeat;
    return sampler;
}

Expected<GltfImage, Error> decodeImage(const tinygltf::Model& model,
                                       size_t image_index,
                                       const std::string& base_dir) {
    if (image_index >= model.images.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: image index is out of range"};
    }
    const tinygltf::Image& source = model.images[image_index];

    unsigned char* decoded = nullptr;
    if (source.bufferView >= 0) {
        if (static_cast<size_t>(source.bufferView) >=
            model.bufferViews.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: image buffer view is invalid"};
        }
        const tinygltf::BufferView& view =
            model.bufferViews[static_cast<size_t>(source.bufferView)];
        if (view.buffer < 0 ||
            static_cast<size_t>(view.buffer) >= model.buffers.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: image buffer is invalid"};
        }
        const tinygltf::Buffer& buffer =
            model.buffers[static_cast<size_t>(view.buffer)];
        if (view.byteOffset + view.byteLength > buffer.data.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: image buffer view is truncated"};
        }
        int width = 0;
        int height = 0;
        int channels = 0;
        decoded = stbi_load_from_memory(
            buffer.data.data() + view.byteOffset,
            static_cast<int>(view.byteLength), &width, &height, &channels,
            4);
        if (decoded == nullptr || width <= 0 || height <= 0) {
            if (decoded != nullptr) {
                stbi_image_free(decoded);
            }
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: failed to decode embedded image " +
                             std::to_string(image_index)};
        }

        GltfImage image;
        image.name = source.name;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        const size_t byte_count = static_cast<size_t>(width) * height * 4u;
        const auto* bytes = reinterpret_cast<const std::byte*>(decoded);
        image.pixels.assign(bytes, bytes + byte_count);
        stbi_image_free(decoded);
        return image;
    }

    if (source.uri.empty()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: image has no uri or buffer view"};
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    const std::string prefix = "data:";
    if (source.uri.rfind(prefix, 0) == 0) {
        const size_t comma = source.uri.find(',');
        if (comma == std::string::npos ||
            source.uri.find(";base64") == std::string::npos) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: only base64 data URIs are "
                         "supported"};
        }
        auto bytes = decodeBase64(source.uri.substr(comma + 1));
        if (!bytes) {
            return bytes.error();
        }
        if (bytes->size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
            return Error{Error::Code::MeshImportFailed,
                         "importGltfScene: data URI image is too large"};
        }
        decoded = stbi_load_from_memory(
            reinterpret_cast<const unsigned char*>(bytes->data()),
            static_cast<int>(bytes->size()), &width, &height, &channels, 4);
    } else {
        const std::filesystem::path image_path =
            std::filesystem::path(base_dir) / source.uri;
        decoded = stbi_load(image_path.string().c_str(), &width, &height,
                            &channels, 4);
    }
    if (decoded == nullptr || width <= 0 || height <= 0) {
        if (decoded != nullptr) {
            stbi_image_free(decoded);
        }
        return Error{Error::Code::MeshImportFailed,
                     "importGltfScene: failed to decode image '" +
                         source.uri + "'"};
    }

    GltfImage image;
    image.name = source.name;
    image.width = static_cast<uint32_t>(width);
    image.height = static_cast<uint32_t>(height);
    const size_t byte_count = static_cast<size_t>(width) * height * 4u;
    const auto* bytes = reinterpret_cast<const std::byte*>(decoded);
    image.pixels.assign(bytes, bytes + byte_count);
    stbi_image_free(decoded);
    return image;
}

}  // namespace loom::detail::gltf
