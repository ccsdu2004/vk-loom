#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include <vulkan/vulkan.h>

#include "../common/FrameLoop.h"

#include "../common/SkinnedAnimation.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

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
    int instances = 12;
    int animation_index = 0;
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/model/Bee.glb";
    CLI::App app{"Loom instanced_skinning sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--model,--glb", model_path,
                   "Path to a skinned .glb/.gltf file");
    app.add_option("--instances", instances, "Instance count");
    app.add_option("--animation", animation_index,
                   "Animation clip index");
    CLI11_PARSE(app, argc, argv);

    instances = std::clamp(instances, 1, 64);
    auto imported = loom::importSkinnedGLTF(model_path);
    if (!imported) {
        std::fprintf(stderr, "importSkinnedGLTF failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }
    if (imported->joints.empty() ||
        imported->joints.size() > kMaxJoints) {
        std::fprintf(stderr, "model has unsupported joint count\n");
        return 1;
    }
    if (imported->animations.empty()) {
        std::fprintf(stderr, "model has no animations\n");
        return 1;
    }
    if (animation_index < 0 ||
        static_cast<size_t>(animation_index) >= imported->animations.size()) {
        animation_index = 0;
    }
    const loom::SkinnedGltfAnimation* animation =
        &imported->animations[static_cast<size_t>(animation_index)];

    std::vector<glm::mat4> bind_joints;
    evaluateSkin(*imported, nullptr, 0.0f, bind_joints);
    loom::BoundingBox bounds = skinnedBounds(*imported, bind_joints);
    if (!bounds.isValid()) {
        bounds = imported->mesh.local_bounds;
    }
    const glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    const float model_scale = 1.8f / max_extent;

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Instanced Skinning",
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
        auto texture = renderer.createTexture(
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = 1,
                              .height = 1},
            std::span<const std::byte>(white));
        if (!texture) {
            return 1;
        }
        albedo_texture = std::move(*texture);
    }

    const uint64_t joint_buffer_size =
        static_cast<uint64_t>(instances) * kMaxJoints *
        sizeof(glm::mat4);
    auto joint_buffer_result = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = joint_buffer_size,
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT});
    if (!joint_buffer_result) {
        std::fprintf(stderr, "createBuffer (joints) failed: %s\n",
                     joint_buffer_result.error().message.c_str());
        return 1;
    }
    auto joint_buffer = std::move(*joint_buffer_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_INSTANCED_SKIN_SHADER_DIR) + "/skin.vert.spv",
        .fragment_shader =
            std::string(LOOM_INSTANCED_SKIN_SHADER_DIR) + "/skin.frag.spv",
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
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setStorage(0, joint_buffer.view());
    (void)material.get()->setTexture(4, albedo_texture.view());
    const std::span<const glm::vec4> base_color(
        &imported->base_color_factor, 1);
    (void)material.get()->setUniform(3, std::as_bytes(base_color));

    std::vector<glm::mat4> flat_joints(
        static_cast<size_t>(instances) * kMaxJoints, glm::mat4(1.0f));
    std::vector<glm::mat4> instance_joints;

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Instanced Skinning",
            "Test: per-instance joint storage + GPU vertex skinning",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("instances", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(draw_mesh.indexCount()),
                    static_cast<uint32_t>(instances));
                hud.draw(command_buffer);
            });
    });

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.0f, 10.0f),
                  glm::vec3(0.0f, 0.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            std::fill(flat_joints.begin(), flat_joints.end(),
                      glm::mat4(1.0f));
            for (int instance = 0; instance < instances; ++instance) {
                const float clip_time = animation->duration > 0.0f
                    ? std::fmod(time + static_cast<float>(instance) * 0.7f,
                                animation->duration)
                    : 0.0f;
                evaluateSkin(*imported, animation, clip_time,
                             instance_joints);
                const size_t offset =
                    static_cast<size_t>(instance) * kMaxJoints;
                const size_t count =
                    std::min(instance_joints.size(), kMaxJoints);
                for (size_t joint = 0; joint < count; ++joint) {
                    flat_joints[offset + joint] = instance_joints[joint];
                }
            }
            (void)renderer.updateBuffer(
                joint_buffer.view(),
                std::as_bytes(std::span<const glm::mat4>(flat_joints)));

            const float orbit = 0.18f * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 10.0f, 4.0f,
                          std::cos(orbit) * 10.0f),
                glm::vec3(0.0f, 0.5f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);
            (void)material.get()->setUniform(5, std::as_bytes(camera_span));
            const glm::vec4 frame_data(
                time, static_cast<float>(instances), 0.0f, 0.0f);
            const std::span<const glm::vec4> frame_span(&frame_data, 1);
            (void)material.get()->setUniform(6, std::as_bytes(frame_span));

            glm::mat4 world =
                glm::scale(glm::mat4(1.0f), glm::vec3(model_scale));
            world = glm::translate(world, -center);
            const std::span<const glm::mat4> world_span(&world, 1);
            (void)material.get()->setUniform(1, std::as_bytes(world_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
