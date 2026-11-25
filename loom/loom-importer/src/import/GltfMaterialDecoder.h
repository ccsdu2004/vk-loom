#pragma once

#include <loom/Error.h>
#include <loom/import/Import.h>

#include <cstddef>
#include <string>

namespace tinygltf {
struct Image;
struct Material;
class Model;
struct Sampler;
}

namespace loom::detail::gltf {

GltfMaterial convertMaterial(const tinygltf::Material& source);

SamplerDesc convertSampler(const tinygltf::Sampler& source);

Expected<GltfImage, Error> decodeImage(const tinygltf::Model& model,
                                       std::size_t image_index,
                                       const std::string& base_dir);

}  // namespace loom::detail::gltf
