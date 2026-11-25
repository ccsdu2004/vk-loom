#include "GltfLoader.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace loom::detail::gltf {
namespace {

bool skipImageData(tinygltf::Image* image, int, std::string*, std::string*,
                   int, int, const unsigned char*, int, void*) {
    if (image != nullptr) {
        image->width = 1;
        image->height = 1;
        image->component = 4;
        image->bits = 8;
        image->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
        image->image = {0, 0, 0, 255};
    }
    return true;
}

}  // namespace

Expected<tinygltf::Model, Error> loadGltfModel(const std::string& path,
                                               std::string_view context) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Error{Error::Code::MeshFileNotFound,
                     std::string(context) + ": cannot open '" + path + "'"};
    }
    file.close();

    tinygltf::TinyGLTF loader;
    loader.SetImageLoader(skipImageData, nullptr);
    tinygltf::Model model;
    std::string error;
    std::string warning;

    const size_t dot = path.find_last_of('.');
    std::string extension;
    if (dot != std::string::npos) {
        extension = path.substr(dot);
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                       });
    }

    bool loaded = false;
    if (extension == ".glb") {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path);
    } else if (extension == ".gltf") {
        loaded = loader.LoadASCIIFromFile(&model, &error, &warning, path);
    } else {
        loaded = loader.LoadBinaryFromFile(&model, &error, &warning, path) ||
                 loader.LoadASCIIFromFile(&model, &error, &warning, path);
    }
    if (!loaded) {
        std::string message =
            std::string(context) + ": failed to load '" + path + "'";
        if (!error.empty()) {
            message += ": " + error;
        }
        return Error{Error::Code::MeshImportFailed, std::move(message)};
    }
    return model;
}

glm::mat4 nodeTransform(const tinygltf::Node& node) {
    if (node.matrix.size() == 16) {
        return glm::make_mat4(node.matrix.data());
    }

    glm::vec3 translation(0.0f);
    if (node.translation.size() == 3) {
        translation = glm::vec3(static_cast<float>(node.translation[0]),
                                static_cast<float>(node.translation[1]),
                                static_cast<float>(node.translation[2]));
    }
    glm::quat rotation(1.0f, 0.0f, 0.0f, 0.0f);
    if (node.rotation.size() == 4) {
        rotation = glm::quat(
            static_cast<float>(node.rotation[3]),
            static_cast<float>(node.rotation[0]),
            static_cast<float>(node.rotation[1]),
            static_cast<float>(node.rotation[2]));
    }
    glm::vec3 scale(1.0f);
    if (node.scale.size() == 3) {
        scale = glm::vec3(static_cast<float>(node.scale[0]),
                          static_cast<float>(node.scale[1]),
                          static_cast<float>(node.scale[2]));
    }
    return glm::translate(glm::mat4(1.0f), translation) *
           glm::mat4_cast(rotation) * glm::scale(glm::mat4(1.0f), scale);
}

std::vector<int> sceneRoots(const tinygltf::Model& model) {
    std::vector<int> roots;
    if (!model.scenes.empty()) {
        const int scene_index =
            (model.defaultScene >= 0 &&
             static_cast<size_t>(model.defaultScene) < model.scenes.size())
                ? model.defaultScene
                : 0;
        roots = model.scenes[static_cast<size_t>(scene_index)].nodes;
    }
    if (roots.empty()) {
        for (size_t i = 0; i < model.nodes.size(); ++i) {
            if (model.nodes[i].mesh >= 0) {
                roots.push_back(static_cast<int>(i));
            }
        }
    }
    return roots;
}

}  // namespace loom::detail::gltf
