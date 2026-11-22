#pragma once

#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include "PostProcess.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace loom::samples {

// Reusable demonstration scene for post-processing samples. Owns the camera,
// the ground/cube/sphere meshes, the standard scene objects, and the bloom
// ground/glow objects. Effect materials, render-graph wiring and effect
// selection stay in the sample.
class SceneGallery {
public:
    using ShaderResolver = std::function<std::string(const char*)>;

    SceneGallery(Renderer& renderer, ShaderResolver shader)
        : renderer_(renderer), shader_(std::move(shader)) {}

    SceneGallery(const SceneGallery&) = delete;
    SceneGallery& operator=(const SceneGallery&) = delete;
    SceneGallery(SceneGallery&&) = delete;
    SceneGallery& operator=(SceneGallery&&) = delete;

    // Creates the scene resources and registers the camera with the renderer.
    // Prints the same diagnostics as the original sample and returns false if a
    // required standard-scene resource could not be created.
    bool initialize(TextureHandle albedo, uint32_t width, uint32_t height) {
        ground_material_ =
            createSceneMaterial(albedo, glm::vec4(0.42f, 0.48f, 0.42f, 1.0f));
        if (!ground_material_) {
            return false;
        }

        auto ground_mesh_result = renderer_.createMesh(
            geometry::makePrimitive(geometry::PrimitiveOptions{
                .type = geometry::PrimitiveType::Plane,
                .width = 24.0f,
                .depth = 24.0f,
                .segments_x = 4,
                .segments_z = 4}));
        auto cube_mesh_result = renderer_.createMesh(
            geometry::makePrimitive(geometry::PrimitiveOptions{
                .type = geometry::PrimitiveType::Cube}));
        geometry::PrimitiveOptions sphere_options;
        sphere_options.type = geometry::PrimitiveType::Sphere;
        sphere_options.radius = 0.6f;
        sphere_options.segments = 32;
        sphere_options.rings = 16;
        auto sphere_mesh_result = renderer_.createMesh(
            geometry::makePrimitive(sphere_options));
        if (!ground_mesh_result || !cube_mesh_result || !sphere_mesh_result) {
            std::fprintf(stderr, "createMesh failed\n");
            return false;
        }
        ground_mesh_ = std::move(*ground_mesh_result);
        cube_mesh_ = std::move(*cube_mesh_result);
        sphere_mesh_ = std::move(*sphere_mesh_result);

        const std::array<glm::vec3, 6> positions = {
            glm::vec3(-3.0f, 0.7f, -1.0f),
            glm::vec3(0.0f, 0.9f, -2.8f),
            glm::vec3(3.0f, 0.6f, 0.5f),
            glm::vec3(-1.5f, 0.6f, 2.5f),
            glm::vec3(2.0f, 0.8f, 2.8f),
            glm::vec3(4.2f, 0.7f, -2.6f),
        };
        const std::array<glm::vec4, 6> colors = {
            glm::vec4(0.95f, 0.55f, 0.25f, 1.0f),
            glm::vec4(0.30f, 0.62f, 0.95f, 1.0f),
            glm::vec4(0.45f, 0.85f, 0.40f, 1.0f),
            glm::vec4(0.95f, 0.35f, 0.75f, 1.0f),
            glm::vec4(0.95f, 0.85f, 0.30f, 1.0f),
            glm::vec4(0.60f, 0.45f, 0.95f, 1.0f),
        };
        for (size_t i = 0; i < positions.size(); ++i) {
            SceneObject object;
            object.sphere = i % 2 == 1;
            object.material = createSceneMaterial(albedo, colors[i]);
            object.position = positions[i];
            object.scale =
                object.sphere ? glm::vec3(1.1f) : glm::vec3(1.3f);
            object.spin = 0.25f + 0.08f * static_cast<float>(i);
            if (!object.material) {
                return false;
            }
            objects_.push_back(std::move(object));
        }

        bloom_ground_material_ = createBloomSceneMaterial(
            glm::vec4(0.15f, 0.16f, 0.19f, 1.0f), glm::vec4(0.0f));

        const std::array<glm::vec3, 3> glow_positions = {
            glm::vec3(-2.8f, 0.15f, 0.0f),
            glm::vec3(0.0f, 0.35f, -0.6f),
            glm::vec3(2.8f, 0.05f, 0.4f),
        };
        const std::array<glm::vec4, 3> glow_colors = {
            glm::vec4(1.0f, 0.42f, 0.16f, 1.0f),
            glm::vec4(0.28f, 0.68f, 1.0f, 1.0f),
            glm::vec4(1.0f, 0.24f, 0.72f, 1.0f),
        };
        const std::array<float, 3> glow_intensities = {4.0f, 3.4f, 3.0f};

        glows_.reserve(glow_positions.size());
        for (size_t i = 0; i < glow_positions.size(); ++i) {
            const glm::vec4 tint = glow_colors[i] * 0.22f;
            const glm::vec4 emissive(
                glm::vec3(glow_colors[i]) * glow_intensities[i], 1.0f);
            GlowItem item;
            item.position = glow_positions[i];
            item.radius = 0.9f;
            item.material = createBloomSceneMaterial(tint, emissive);
            glows_.push_back(std::move(item));
        }

        bloom_ready_ =
            static_cast<bool>(bloom_ground_material_) && !glows_.empty() &&
            std::all_of(glows_.begin(), glows_.end(),
                        [](const GlowItem& item) {
                            return static_cast<bool>(item.material);
                        });

        camera_.setPerspective(45.0f,
                               static_cast<float>(width) /
                                   static_cast<float>(height),
                               0.1f, 100.0f);
        camera_.lookAt(glm::vec3(0.0f, 4.0f, 9.0f),
                       glm::vec3(0.0f, 0.8f, 0.0f),
                       glm::vec3(0.0f, 1.0f, 0.0f));
        renderer_.setCamera(&camera_);
        return true;
    }

    Camera& camera() noexcept { return camera_; }
    const Camera& camera() const noexcept { return camera_; }

    bool bloomReady() const noexcept { return bloom_ready_; }

    // Advances the camera orbit and updates the scene object view-projection
    // uniforms. `bloom_effect` selects the bloom camera framing, matching the
    // original sample (independent of bloom resource readiness).
    void update(float time_seconds, uint32_t width, uint32_t height,
                bool bloom_effect) {
        const float aspect = static_cast<float>(width) /
                             static_cast<float>(height);
        camera_.setPerspective(45.0f, aspect, 0.1f, 100.0f);
        if (bloom_effect) {
            const float orbit = 0.16f * std::sin(time_seconds * 0.18f);
            camera_.lookAt(
                glm::vec3(std::sin(orbit) * 8.0f, 2.6f,
                          std::cos(orbit) * 8.0f),
                glm::vec3(0.0f, 0.2f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));
        } else {
            const float orbit = 0.18f * std::sin(time_seconds * 0.18f);
            camera_.lookAt(
                glm::vec3(std::sin(orbit) * 9.0f, 4.0f,
                          std::cos(orbit) * 9.0f),
                glm::vec3(0.0f, 0.8f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));
        }

        const glm::mat4 view_projection = camera_.viewProjection();
        setUniform(ground_material_, 2, view_projection);
        for (SceneObject& object : objects_) {
            setUniform(object.material, 2, view_projection);
        }
        setUniform(bloom_ground_material_, 2, view_projection);
        for (GlowItem& item : glows_) {
            setUniform(item.material, 2, view_projection);
        }
    }

    // Draws the bloom scene when `bloom_effect` is set and the bloom resources
    // are available; otherwise draws the standard scene.
    void draw(Renderer& renderer, bool bloom_effect,
              float time_seconds) const {
        if (bloom_effect && bloom_ready_) {
            glm::mat4 ground = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -1.0f, 0.0f));
            ground = glm::scale(ground, glm::vec3(20.0f, 0.1f, 20.0f));
            renderer.draw(cube_mesh_, bloom_ground_material_, ground);

            for (size_t i = 0; i < glows_.size(); ++i) {
                const GlowItem& item = glows_[i];
                const float bob = 0.12f * std::sin(
                    time_seconds * 1.4f + static_cast<float>(i));
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f),
                    item.position + glm::vec3(0.0f, bob, 0.0f));
                world = glm::scale(world, glm::vec3(item.radius / 0.6f));
                renderer.draw(sphere_mesh_, item.material, world);
            }
        } else {
            glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f));
            renderer.draw(ground_mesh_, ground_material_, ground_world);
            for (const SceneObject& object : objects_) {
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), object.position);
                world = glm::rotate(world, time_seconds * object.spin,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, object.scale);
                renderer.draw(object.sphere ? sphere_mesh_ : cube_mesh_,
                              object.material, world);
            }
        }
    }

private:
    struct SceneObject {
        bool sphere = false;
        MaterialOwner material;
        glm::vec3 position;
        glm::vec3 scale{1.0f};
        float spin = 0.0f;
    };

    struct GlowItem {
        glm::vec3 position;
        float radius = 0.9f;
        MaterialOwner material;
    };

    template <typename T>
    static void setUniform(MaterialOwner& material, uint32_t binding,
                           const T& value) {
        if (!material) {
            return;
        }
        const std::span<const T> data(&value, 1);
        (void)material.get()->setUniform(binding, std::as_bytes(data));
    }

    static bool bindTexture(MaterialOwner& material, uint32_t binding,
                            TextureHandle texture) {
        if (!material) {
            return false;
        }
        auto result = material.get()->setTexture(binding, texture);
        if (!result) {
            std::fprintf(stderr,
                         "warning: texture binding %u failed: %s; disabling "
                         "that effect\n",
                         binding, result.error().message.c_str());
            material = MaterialOwner{};
            return false;
        }
        return true;
    }

    MaterialOwner createSceneMaterial(TextureHandle albedo, glm::vec4 tint) {
        auto material = renderer_.createMaterial(MaterialDesc{
            .vertex_shader = shader_("scene.vert.spv"),
            .fragment_shader = shader_("scene.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, scene_sampler_}},
            .requires_depth = true,
            .cull_mode = CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return MaterialOwner{};
        }
        if (!bindTexture(*material, 0, albedo)) {
            return MaterialOwner{};
        }
        setUniform(*material, 3, tint);
        return std::move(*material);
    }

    MaterialOwner createBloomSceneMaterial(glm::vec4 tint,
                                           glm::vec4 emissive) {
        auto material = renderer_.createMaterial(MaterialDesc{
            .vertex_shader = shader_("bloom_scene.vert.spv"),
            .fragment_shader = shader_("bloom_scene.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr,
                         "createMaterial (bloom scene) failed: %s\n",
                         material.error().message.c_str());
            return MaterialOwner{};
        }
        setUniform(*material, 3, tint);
        setUniform(*material, 4, emissive);
        return std::move(*material);
    }

    Renderer& renderer_;
    ShaderResolver shader_;
    SamplerDesc scene_sampler_ = linearRepeatSampler();
    Camera camera_;
    MeshOwner ground_mesh_;
    MeshOwner cube_mesh_;
    MeshOwner sphere_mesh_;
    MaterialOwner ground_material_;
    std::vector<SceneObject> objects_;
    MaterialOwner bloom_ground_material_;
    std::vector<GlowItem> glows_;
    bool bloom_ready_ = false;
};

}  // namespace loom::samples
