#pragma once

#include <loom/Renderer.h>
#include <loom/import/Import.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace loom::samples {

struct ModelPushConstants {
    glm::vec4 light_position{3.0f, 4.0f, 2.0f, 1.0f};
    glm::vec4 light_color{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec4 camera_position{0.0f, 0.0f, 3.0f, 1.0f};
    glm::vec4 base_color{0.72f, 0.75f, 0.82f, 1.0f};
};

struct ViewMesh {
    loom::MeshOwner mesh;
    glm::vec3 center{0.0f};
    float scale = 1.0f;
};

inline std::filesystem::path sourceSamplesDir() {
    std::filesystem::path source = __FILE__;
    std::error_code error;
    if (source.is_relative()) {
        const std::filesystem::path absolute =
            std::filesystem::absolute(source, error);
        if (!error) {
            source = absolute;
        }
    }
    return source.parent_path().parent_path();
}

inline std::filesystem::path resolveAsset(const char* relative_path) {
    std::error_code error;
    std::vector<std::filesystem::path> roots;
    roots.push_back(sourceSamplesDir());

    const std::filesystem::path current = std::filesystem::current_path(error);
    if (!error) {
        roots.push_back(current / "samples");
        roots.push_back(current / ".." / "samples");
    }

    for (const std::filesystem::path& root : roots) {
        const std::filesystem::path candidate = root / relative_path;
        if (std::filesystem::exists(candidate, error) && !error) {
            return candidate;
        }
        error.clear();
    }
    return roots.front() / relative_path;
}

inline bool loadObjViewMesh(loom::Renderer& renderer, const std::string& path,
                            bool import_texcoords, const char* label,
                            ViewMesh& out) {
    loom::ObjImportOptions options;
    options.import_texcoords = import_texcoords;
    auto imported = loom::importObj(path, options);
    if (!imported) {
        std::fprintf(stderr, "importObj (%s) failed for '%s': %s\n", label,
                     path.c_str(), imported.error().message.c_str());
        return false;
    }

    loom::MeshData mesh_data = std::move(*imported);
    const loom::BoundingBox& bounds = mesh_data.local_bounds;
    out.center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    out.scale = 1.6f / max_extent;

    auto created = renderer.createMesh(std::move(mesh_data));
    if (!created) {
        std::fprintf(stderr, "createMesh (%s) failed: %s\n", label,
                     created.error().message.c_str());
        return false;
    }
    out.mesh = std::move(*created);
    return true;
}

inline loom::Expected<loom::MaterialOwner, loom::Error> createModelMaterial(
    loom::Renderer& renderer, loom::MaterialDesc desc) {
    return renderer.createMaterial(std::move(desc));
}

inline bool createModelMaterial(loom::Renderer& renderer,
                                loom::MaterialDesc desc, const char* label,
                                loom::MaterialOwner& out) {
    auto created = renderer.createMaterial(std::move(desc));
    if (!created) {
        std::fprintf(stderr, "createMaterial (%s) failed: %s\n", label,
                     created.error().message.c_str());
        return false;
    }
    out = std::move(*created);
    return true;
}

template <typename T>
bool setUniform(loom::Material& material, uint32_t binding, const T& value,
                const char* label = nullptr) {
    const std::span<const T> span(&value, 1);
    auto written = material.setUniform(binding, std::as_bytes(span));
    if (!written) {
        if (label != nullptr) {
            std::fprintf(stderr, "setUniform (%s) failed: %s\n", label,
                         written.error().message.c_str());
        } else {
            std::fprintf(stderr, "setUniform failed: %s\n",
                         written.error().message.c_str());
        }
        return false;
    }
    return true;
}

template <typename T>
bool setUniform(const loom::MaterialOwner& material, uint32_t binding,
                const T& value, const char* label = nullptr) {
    return setUniform(*material.get(), binding, value, label);
}

template <typename T>
bool setPushConstants(loom::Material& material, const T& value,
                      const char* label = nullptr) {
    const std::span<const T> span(&value, 1);
    auto pushed = material.setPushConstants(std::as_bytes(span));
    if (!pushed) {
        if (label != nullptr) {
            std::fprintf(stderr, "setPushConstants (%s) failed: %s\n", label,
                         pushed.error().message.c_str());
        } else {
            std::fprintf(stderr, "setPushConstants failed: %s\n",
                         pushed.error().message.c_str());
        }
        return false;
    }
    return true;
}

template <typename T>
bool setPushConstants(const loom::MaterialOwner& material, const T& value,
                      const char* label = nullptr) {
    return setPushConstants(*material.get(), value, label);
}

inline glm::mat4 modelWorldTransform(const glm::vec3& center, float scale,
                                     float angle_radians,
                                     const glm::vec3& axis =
                                         glm::vec3(0.0f, 1.0f, 0.0f)) {
    glm::mat4 world =
        glm::rotate(glm::mat4(1.0f), angle_radians, axis);
    world = glm::scale(world, glm::vec3(scale));
    world = glm::translate(world, -center);
    return world;
}

inline glm::mat4 modelWorldTransform(const ViewMesh& mesh,
                                     float angle_radians,
                                     const glm::vec3& axis =
                                         glm::vec3(0.0f, 1.0f, 0.0f)) {
    return modelWorldTransform(mesh.center, mesh.scale, angle_radians, axis);
}

}  // namespace loom::samples
