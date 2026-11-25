#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include "../common/SkinnedScene.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using loom::samples::evaluateSkin;
using loom::samples::kMaxJoints;

enum class Mode {
    Single,
    Blend,
    Instanced,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Single:
            return "single";
        case Mode::Blend:
            return "blend";
        case Mode::Instanced:
            return "instanced";
    }
    return "single";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "single") {
        mode = Mode::Single;
        return true;
    }
    if (value == "blend") {
        mode = Mode::Blend;
        return true;
    }
    if (value == "instanced") {
        mode = Mode::Instanced;
        return true;
    }
    return false;
}

std::string shaderPath(const char* name) {
    return std::string(LOOM_SKINNED_DEMO_SHADER_DIR) + "/" + name;
}

float clipDuration(const loom::anim::AnimationClip* clip) {
    return clip != nullptr && clip->duration() > 0.0f ? clip->duration()
                                                      : 1.0f;
}

const loom::anim::AnimationClip* clipAt(
    const std::vector<loom::anim::AnimationClip>& clips, int index,
    bool use_last) {
    if (clips.empty()) {
        return nullptr;
    }
    if (index < 0 || static_cast<size_t>(index) >= clips.size()) {
        index = use_last ? static_cast<int>(clips.size()) - 1 : 0;
    }
    return &clips[static_cast<size_t>(index)];
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string mode_name = "single";
    int animation_index = 0;
    int animation_a = 0;
    int animation_b = 1;
    float blend_speed = 0.8f;
    int instances = 12;
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/model/Bee.glb";

    CLI::App app{"Loom merged skinned demo (single / blend / instanced)"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name,
                   "Initial mode: single, blend, or instanced");
    app.add_option("--model,--glb", model_path,
                   "Path to a skinned .glb/.gltf file");
    app.add_option("--animation", animation_index,
                   "Animation clip index (single / instanced modes)");
    app.add_option("--animation-a", animation_a,
                   "First clip index (blend mode)");
    app.add_option("--animation-b", animation_b,
                   "Second clip index (blend mode)");
    app.add_option("--blend-speed", blend_speed,
                   "Cross-fade oscillation speed (blend mode)");
    app.add_option("--instances", instances,
                   "Instance count (instanced mode)");
    CLI11_PARSE(app, argc, argv);

    Mode mode = Mode::Single;
    if (!parseMode(mode_name, mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using single\n",
                     mode_name.c_str());
        mode = Mode::Single;
    }
    instances = std::clamp(instances, 1, 64);

    loom::samples::SkinnedSceneModel scene;
    if (!loom::samples::loadSkinnedSceneModel(model_path, scene)) {
        return 1;
    }
    const loom::SkinnedGltfData& imported = scene.data;

    std::vector<loom::anim::AnimationClip> clips;
    clips.reserve(imported.animations.size());
    for (const loom::SkinnedGltfAnimation& animation : imported.animations) {
        clips.push_back(loom::samples::makeAnimationClip(animation));
    }

    const loom::anim::AnimationClip* single_clip =
        clipAt(clips, animation_index, false);
    const loom::anim::AnimationClip* clip_a =
        clipAt(clips, animation_a, false);
    const loom::anim::AnimationClip* clip_b =
        clipAt(clips, animation_b, true);

    if (clips.empty()) {
        std::printf("model has no animations; rendering bind pose\n");
    } else {
        std::printf("animations: %zu | single: %s | blend: %s <-> %s\n",
                    clips.size(),
                    single_clip != nullptr ? single_clip->name().c_str()
                                           : "-",
                    clip_a != nullptr ? clip_a->name().c_str() : "-",
                    clip_b != nullptr ? clip_b->name().c_str() : "-");
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Skinned Demo",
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

    loom::samples::SkinnedSceneConfig scene_config;
    scene_config.shaders.skin_vertex_shader = shaderPath("skin.vert.spv");
    scene_config.shaders.skin_fragment_shader = shaderPath("skin.frag.spv");
    scene_config.shaders.instanced_vertex_shader =
        shaderPath("skin_instanced.vert.spv");
    scene_config.shaders.instanced_fragment_shader =
        shaderPath("skin_instanced.frag.spv");
    scene_config.instance_count = instances;

    loom::samples::SkinnedSceneResources resources;
    if (!loom::samples::createSkinnedSceneResources(renderer, scene,
                                                    scene_config,
                                                    resources)) {
        return 1;
    }

    std::vector<glm::mat4> joint_matrices(kMaxJoints, glm::mat4(1.0f));
    std::vector<glm::mat4> skinned_joints;
    std::vector<glm::mat4> joints_a;
    std::vector<glm::mat4> joints_b;
    std::vector<glm::mat4> flat_joints(
        static_cast<size_t>(instances) * kMaxJoints, glm::mat4(1.0f));

    renderer.graph().clear();
    renderer.graph().addPass("skinned_demo", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& draw_mesh = *resources.mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                if (mode == Mode::Instanced) {
                    command_buffer.bindMaterial(
                        resources.instanced_material.view(),
                        draw_mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(draw_mesh.indexCount()),
                        static_cast<uint32_t>(instances));
                } else {
                    command_buffer.bindMaterial(
                        resources.skin_material.view(),
                        draw_mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(draw_mesh.indexCount()), 1);
                }
            });
    });

    std::printf(
        "mode: %s (1=single, 2=blend, 3=instanced) | "
        "drag LMB: rotate | RMB: reset | wheel: zoom\n",
        modeName(mode));
    std::printf("model: %s\n", model_path.c_str());

    float yaw = 0.0f;
    float pitch = -0.15f;
    float distance = 3.4f;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::Num1).pressed) {
                mode = Mode::Single;
                std::printf("mode: %s\n", modeName(mode));
            }
            if (window.keyState(loom::Key::Num2).pressed) {
                mode = Mode::Blend;
                std::printf("mode: %s\n", modeName(mode));
            }
            if (window.keyState(loom::Key::Num3).pressed) {
                mode = Mode::Instanced;
                std::printf("mode: %s\n", modeName(mode));
            }

            const loom::MouseState& mouse = window.mouseState();
            if (mode != Mode::Instanced) {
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
                        distance *
                            std::exp(static_cast<float>(-mouse.scroll_y) *
                                     0.12f),
                        1.8f, 10.0f);
                }
            }

            const float time = context.frameParams().time_seconds;

            switch (mode) {
                case Mode::Single: {
                    const float clip_time =
                        single_clip != nullptr
                            ? std::fmod(time, clipDuration(single_clip))
                            : 0.0f;
                    evaluateSkin(imported, single_clip, clip_time,
                                 skinned_joints);
                    std::fill(joint_matrices.begin(), joint_matrices.end(),
                              glm::mat4(1.0f));
                    for (size_t joint = 0;
                         joint < skinned_joints.size() &&
                         joint < joint_matrices.size();
                         ++joint) {
                        joint_matrices[joint] = skinned_joints[joint];
                    }
                    break;
                }
                case Mode::Blend: {
                    const float phase = std::fmod(time, 1.0f);
                    const float time_a =
                        phase * clipDuration(clip_a);
                    const float time_b =
                        phase * clipDuration(clip_b);
                    evaluateSkin(imported, clip_a, time_a, joints_a);
                    evaluateSkin(imported, clip_b, time_b, joints_b);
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
                    break;
                }
                case Mode::Instanced: {
                    std::fill(flat_joints.begin(), flat_joints.end(),
                              glm::mat4(1.0f));
                    const float duration = clipDuration(single_clip);
                    for (int instance = 0; instance < instances;
                         ++instance) {
                        const float clip_time =
                            std::fmod(time + static_cast<float>(instance) *
                                                 0.7f,
                                      duration);
                        evaluateSkin(imported, single_clip, clip_time,
                                     skinned_joints);
                        const size_t offset =
                            static_cast<size_t>(instance) * kMaxJoints;
                        const size_t count = std::min(
                            skinned_joints.size(),
                            static_cast<size_t>(kMaxJoints));
                        for (size_t joint = 0; joint < count; ++joint) {
                            flat_joints[offset + joint] =
                                skinned_joints[joint];
                        }
                    }
                    (void)renderer.updateBuffer(
                        resources.joint_buffer.view(),
                        std::as_bytes(
                            std::span<const glm::mat4>(flat_joints)));
                    const glm::vec4 frame_data(
                        time, static_cast<float>(instances), 0.0f, 0.0f);
                    const std::span<const glm::vec4> frame_span(
                        &frame_data, 1);
                    (void)resources.instanced_material.get()->setUniform(
                        6, std::as_bytes(frame_span));
                    break;
                }
            }

            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            if (mode == Mode::Instanced) {
                const float orbit = 0.18f * std::sin(time * 0.16f);
                camera.lookAt(
                    glm::vec3(std::sin(orbit) * 10.0f, 4.0f,
                              std::cos(orbit) * 10.0f),
                    glm::vec3(0.0f, 0.5f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));
            } else {
                camera.lookAt(glm::vec3(0.0f, 0.2f, distance),
                              glm::vec3(0.0f, 0.0f, 0.0f),
                              glm::vec3(0.0f, 1.0f, 0.0f));
            }

            glm::mat4 world =
                glm::scale(glm::mat4(1.0f), glm::vec3(scene.scale));
            world = glm::translate(world, -scene.center);
            if (mode != Mode::Instanced) {
                world = glm::rotate(world, yaw,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::rotate(world, pitch,
                                    glm::vec3(1.0f, 0.0f, 0.0f));
            }

            loom::Material* active_material =
                mode == Mode::Instanced ? resources.instanced_material.get()
                                        : resources.skin_material.get();

            if (mode != Mode::Instanced) {
                const std::span<const glm::mat4> joint_span(
                    joint_matrices);
                (void)active_material->setUniform(
                    0, std::as_bytes(joint_span));
            }

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            (void)active_material->setUniform(
                2, std::as_bytes(view_projection_span));

            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);
            (void)active_material->setUniform(
                5, std::as_bytes(camera_span));

            const std::span<const glm::mat4> world_span(&world, 1);
            (void)active_material->setUniform(
                1, std::as_bytes(world_span));

            return true;
        });
}
