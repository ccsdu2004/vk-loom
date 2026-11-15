#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include "../common/SkinnedAnimation.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>



using loom::samples::evaluateSkin;
using loom::samples::kMaxJoints;
using loom::samples::skinnedBounds;

int main(int argc, char** argv) {
    int frames = 0;
    int animation_a = 0;
    int animation_b = 1;
    float blend_speed = 0.8f;
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/model/Bee.glb";
    CLI::App app{"Loom animation_blending sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--model,--glb", model_path,
                   "Path to a skinned .glb/.gltf file");
    app.add_option("--animation-a", animation_a, "First clip index");
    app.add_option("--animation-b", animation_b, "Second clip index");
    app.add_option("--blend-speed", blend_speed,
                   "Cross-fade oscillation speed");
    CLI11_PARSE(app, argc, argv);

    auto imported = loom::importSkinnedGLTF(model_path);
    if (!imported) {
        std::fprintf(stderr, "importSkinnedGLTF failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }
    if (imported->joints.empty()) {
        std::fprintf(stderr, "model has no joints\n");
        return 1;
    }
    if (imported->joints.size() > kMaxJoints) {
        std::fprintf(stderr, "model has %zu joints; limit is %zu\n",
                     imported->joints.size(), kMaxJoints);
        return 1;
    }

    if (imported->animations.empty()) {
        std::fprintf(stderr, "model has no animations\n");
        return 1;
    }
    if (animation_a < 0 ||
        static_cast<size_t>(animation_a) >= imported->animations.size()) {
        animation_a = 0;
    }
    if (animation_b < 0 ||
        static_cast<size_t>(animation_b) >= imported->animations.size()) {
        animation_b = static_cast<int>(imported->animations.size()) - 1;
    }
    const loom::SkinnedGltfAnimation* clip_a =
        &imported->animations[static_cast<size_t>(animation_a)];
    const loom::SkinnedGltfAnimation* clip_b =
        &imported->animations[static_cast<size_t>(animation_b)];
    std::printf("blending: %s <-> %s (%.2f s, %zu joints)\n",
                clip_a->name.c_str(), clip_b->name.c_str(),
                clip_a->duration, imported->joints.size());

    std::vector<glm::mat4> bind_joint_matrices;
    evaluateSkin(*imported, nullptr, 0.0f, bind_joint_matrices);
    loom::BoundingBox bounds =
        skinnedBounds(*imported, bind_joint_matrices);
    if (!bounds.isValid()) {
        bounds = imported->mesh.local_bounds;
    }
    const glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    const float model_scale = 1.8f / max_extent;

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Animation Blending",
        .width = 1280,
        .height = 720,
        .resizable = true,
    });
    if (!window_result) {
        std::fprintf(stderr, "Window::create failed: %s\n",
                     window_result.error().message.c_str());
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result =
        loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::create failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.2f, 3.4f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(imported->mesh);
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    loom::TextureOwner albedo_texture;
    if (imported->has_base_color_texture) {
        auto texture = renderer.createTexture(
            imported->base_color_texture.desc,
            std::span<const std::byte>(imported->base_color_texture.pixels));
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return 1;
        }
        albedo_texture = std::move(*texture);
    } else {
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
            return 1;
        }
        albedo_texture = std::move(*texture);
    }

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_BLEND_SHADER_DIR) + "/skin.vert.spv",
        .fragment_shader =
            std::string(LOOM_BLEND_SHADER_DIR) + "/skin.frag.spv",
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
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setTexture(4, albedo_texture.view());
    const std::span<const glm::vec4> base_color(
        &imported->base_color_factor, 1);
    (void)material.get()->setUniform(3, std::as_bytes(base_color));

    std::vector<glm::mat4> joint_matrices(kMaxJoints, glm::mat4(1.0f));
    std::vector<glm::mat4> joints_a;
    std::vector<glm::mat4> joints_b;

    std::printf(
        "drag LMB: rotate | RMB: reset | wheel: zoom | model: %s\n",
        model_path.c_str());

    float yaw = 0.0f;
    float pitch = -0.15f;
    float distance = 3.4f;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const loom::MouseState& mouse = window.mouseState();
            if (mouse.left.down) {
                yaw += static_cast<float>(mouse.delta_x) * 0.01f;
                pitch = std::clamp(
                    pitch + static_cast<float>(mouse.delta_y) * 0.01f,
                    -1.2f, 1.2f);
            }
            if (mouse.right.pressed) {
                yaw = 0.0f;
                pitch = -0.15f;
                distance = 3.4f;
            }
            if (mouse.scroll_y != 0.0) {
                distance = std::clamp(
                    distance * std::exp(static_cast<float>(-mouse.scroll_y) *
                                        0.12f),
                    1.8f, 10.0f);
            }

            const float time = context.frameParams().time_seconds;
            const float phase = std::fmod(time, 1.0f);
            const float time_a = phase * clip_a->duration;
            const float time_b = phase * clip_b->duration;
            evaluateSkin(*imported, clip_a, time_a, joints_a);
            evaluateSkin(*imported, clip_b, time_b, joints_b);
            const float blend =
                0.5f + 0.5f * std::sin(time * blend_speed);
            std::fill(joint_matrices.begin(), joint_matrices.end(),
                      glm::mat4(1.0f));
            const size_t joint_count =
                std::min({joints_a.size(), joints_b.size(),
                          joint_matrices.size()});
            for (size_t joint = 0; joint < joint_count; ++joint) {
                joint_matrices[joint] =
                    joints_a[joint] * (1.0f - blend) +
                    joints_b[joint] * blend;
            }

            const std::span<const glm::mat4> joint_span(joint_matrices);
            (void)material.get()->setUniform(
                0, std::as_bytes(joint_span));

            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(glm::vec3(0.0f, 0.2f, distance),
                          glm::vec3(0.0f, 0.0f, 0.0f),
                          glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            (void)material.get()->setUniform(
                2, std::as_bytes(view_projection_span));

            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);
            (void)material.get()->setUniform(
                5, std::as_bytes(camera_span));

            glm::mat4 world =
                glm::scale(glm::mat4(1.0f), glm::vec3(model_scale));
            world = glm::translate(world, -center);
            world = glm::rotate(world, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            world = glm::rotate(world, pitch, glm::vec3(1.0f, 0.0f, 0.0f));
            renderer.draw(mesh, material, world);
            return true;
        });
}
