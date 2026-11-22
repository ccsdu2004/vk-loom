#pragma once

#include <loom/Renderer.h>

#include <vulkan/vulkan.h>

#include <glm/glm.hpp>

#include "SkinnedAnimation.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace loom::samples {

struct SkinnedMaterialPaths {
    std::string skin_vertex_shader;
    std::string skin_fragment_shader;
    std::string instanced_vertex_shader;
    std::string instanced_fragment_shader;
};

// CPU-side skinned model with a bind-pose normalization transform.
struct SkinnedSceneModel {
    loom::SkinnedGltfData data;
    glm::vec3 center{0.0f};
    float scale = 1.0f;
};

// GPU resources shared by the single, blend and instanced rendering paths.
struct SkinnedSceneResources {
    loom::MeshOwner mesh;
    loom::TextureOwner albedo_texture;
    loom::MaterialOwner skin_material;
    loom::MaterialOwner instanced_material;
    loom::BufferOwner joint_buffer;
};

struct SkinnedSceneConfig {
    SkinnedMaterialPaths shaders;
    int instance_count = 12;
};

// Imports and validates the skinned model, then computes the bind-pose
// center/scale used to frame it.
inline bool loadSkinnedSceneModel(const std::string& path,
                                  SkinnedSceneModel& out,
                                  float target_extent = 1.8f) {
    auto imported = loom::importSkinnedGLTF(path);
    if (!imported) {
        std::fprintf(stderr, "importSkinnedGLTF failed: %s\n",
                     imported.error().message.c_str());
        return false;
    }
    if (imported->joints.empty()) {
        std::fprintf(stderr, "model has no joints\n");
        return false;
    }
    if (imported->joints.size() > kMaxJoints) {
        std::fprintf(stderr, "model has %zu joints; limit is %zu\n",
                     imported->joints.size(), kMaxJoints);
        return false;
    }

    out.data = std::move(*imported);

    std::vector<glm::mat4> bind_joint_matrices;
    evaluateSkin(out.data, nullptr, 0.0f, bind_joint_matrices);
    loom::BoundingBox bounds = skinnedBounds(out.data, bind_joint_matrices);
    if (!bounds.isValid()) {
        bounds = out.data.mesh.local_bounds;
    }
    out.center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    out.scale = target_extent / max_extent;
    return true;
}

// Creates the albedo texture for the skinned primitive. Models without a base
// color texture get a 1x1 white fallback.
inline bool createSkinnedSceneAlbedoTexture(
    loom::Renderer& renderer, const loom::SkinnedGltfData& data,
    loom::TextureOwner& out) {
    if (data.has_base_color_texture) {
        auto texture = renderer.createTexture(
            data.base_color_texture.desc,
            std::span<const std::byte>(data.base_color_texture.pixels));
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return false;
        }
        out = std::move(*texture);
        return true;
    }

    const std::array<std::byte, 4> white = {
        std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF},
        std::byte{0xFF}};
    loom::TextureDesc desc;
    desc.format = loom::TextureFormat::RGBA8_SRGB;
    desc.width = 1;
    desc.height = 1;
    auto texture = renderer.createTexture(
        desc, std::span<const std::byte>(white));
    if (!texture) {
        std::fprintf(stderr, "createTexture (white) failed: %s\n",
                     texture.error().message.c_str());
        return false;
    }
    out = std::move(*texture);
    return true;
}

inline bool createSkinnedSceneMesh(loom::Renderer& renderer,
                                   const loom::SkinnedGltfData& data,
                                   loom::MeshOwner& out) {
    auto mesh_result = renderer.createMesh(data.mesh);
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return false;
    }
    out = std::move(*mesh_result);
    return true;
}

// Creates the two graphics materials, binds the albedo texture and uploads the
// model's base color factor.
inline bool createSkinnedSceneMaterials(
    loom::Renderer& renderer, const loom::SkinnedGltfData& data,
    loom::TextureHandle albedo_texture, const SkinnedMaterialPaths& paths,
    loom::MaterialOwner& skin_out, loom::MaterialOwner& instanced_out) {
    auto skin_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = paths.skin_vertex_shader,
        .fragment_shader = paths.skin_fragment_shader,
        .uniform_buffers = {
            {0, static_cast<uint32_t>(kMaxJoints * sizeof(glm::mat4))},
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{4}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!skin_material_result) {
        std::fprintf(stderr, "createMaterial (skin) failed: %s\n",
                     skin_material_result.error().message.c_str());
        return false;
    }
    skin_out = std::move(*skin_material_result);

    auto instanced_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = paths.instanced_vertex_shader,
            .fragment_shader = paths.instanced_fragment_shader,
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                {5, static_cast<uint32_t>(sizeof(glm::vec4))},
                {6, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .storage_buffers = {{0}},
            .image_views = {{4}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::None,
        });
    if (!instanced_material_result) {
        std::fprintf(stderr, "createMaterial (instanced) failed: %s\n",
                     instanced_material_result.error().message.c_str());
        return false;
    }
    instanced_out = std::move(*instanced_material_result);

    const std::span<const glm::vec4> base_color(&data.base_color_factor, 1);
    for (loom::MaterialOwner* material : {&skin_out, &instanced_out}) {
        (void)material->get()->setTexture(4, albedo_texture);
        (void)material->get()->setUniform(3, std::as_bytes(base_color));
    }
    return true;
}

// Allocates the per-instance joint storage buffer and binds it to the
// instanced material's storage slot 0.
inline bool createSkinnedSceneJointBuffer(loom::Renderer& renderer,
                                          int instance_count,
                                          loom::Material& instanced_material,
                                          loom::BufferOwner& out) {
    const uint64_t joint_buffer_size =
        static_cast<uint64_t>(instance_count) * kMaxJoints *
        sizeof(glm::mat4);
    auto joint_buffer_result = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = joint_buffer_size,
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT});
    if (!joint_buffer_result) {
        std::fprintf(stderr, "createBuffer (joints) failed: %s\n",
                     joint_buffer_result.error().message.c_str());
        return false;
    }
    out = std::move(*joint_buffer_result);
    (void)instanced_material.setStorage(0, out.view());
    return true;
}

// Creates every GPU resource needed by the skinned scene. Call after the
// renderer exists; the renderer must outlive the resources.
inline bool createSkinnedSceneResources(loom::Renderer& renderer,
                                        const SkinnedSceneModel& model,
                                        const SkinnedSceneConfig& config,
                                        SkinnedSceneResources& out) {
    if (!createSkinnedSceneMesh(renderer, model.data, out.mesh)) {
        return false;
    }
    if (!createSkinnedSceneAlbedoTexture(renderer, model.data,
                                         out.albedo_texture)) {
        return false;
    }
    if (!createSkinnedSceneMaterials(renderer, model.data,
                                     out.albedo_texture.view(),
                                     config.shaders, out.skin_material,
                                     out.instanced_material)) {
        return false;
    }
    if (!createSkinnedSceneJointBuffer(renderer, config.instance_count,
                                       *out.instanced_material.get(),
                                       out.joint_buffer)) {
        return false;
    }
    return true;
}

}  // namespace loom::samples
