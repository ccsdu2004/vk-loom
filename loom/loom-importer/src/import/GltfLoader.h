#pragma once

#include <loom/Error.h>

#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
#include <tiny_gltf.h>

namespace loom::detail::gltf {

Expected<tinygltf::Model, Error> loadGltfModel(const std::string& path,
                                               std::string_view context);

glm::mat4 nodeTransform(const tinygltf::Node& node);

std::vector<int> sceneRoots(const tinygltf::Model& model);

}  // namespace loom::detail::gltf
