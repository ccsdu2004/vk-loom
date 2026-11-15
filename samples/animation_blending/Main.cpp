#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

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

namespace {

constexpr size_t kMaxJoints = 128;

glm::vec4 sampleVector(const loom::SkinnedGltfSampler& sampler,
                       float time) {
    const auto& times = sampler.times;
    const auto& values = sampler.values;
    if (times.empty() || values.empty()) {
        return glm::vec4(0.0f);
    }
    if (time <= times.front()) {
        return values.front();
    }
    if (time >= times.back()) {
        return values.back();
    }
    const auto next = std::upper_bound(times.begin(), times.end(), time);
    const size_t index =
        static_cast<size_t>(next - times.begin()) - 1;
    if (sampler.step || index + 1 >= times.size()) {
        return values[index];
    }
    const float span = times[index + 1] - times[index];
    const float alpha = span > 0.0f ? (time - times[index]) / span : 0.0f;
    return glm::mix(values[index], values[index + 1], alpha);
}

glm::quat sampleRotation(const loom::SkinnedGltfSampler& sampler,
                         float time) {
    const auto& times = sampler.times;
    const auto& values = sampler.values;
    if (times.empty() || values.empty()) {
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    const auto toQuat = [](const glm::vec4& value) {
        return glm::quat(value.w, value.x, value.y, value.z);
    };
    if (time <= times.front()) {
        return toQuat(values.front());
    }
    if (time >= times.back()) {
        return toQuat(values.back());
    }
    const auto next = std::upper_bound(times.begin(), times.end(), time);
    const size_t index =
        static_cast<size_t>(next - times.begin()) - 1;
    if (sampler.step || index + 1 >= times.size()) {
        return toQuat(values[index]);
    }
    const float span = times[index + 1] - times[index];
    const float alpha = span > 0.0f ? (time - times[index]) / span : 0.0f;
    return glm::normalize(glm::slerp(toQuat(values[index]),
                                    toQuat(values[index + 1]), alpha));
}


void evaluateSkin(const loom::SkinnedGltfData& data,
                  const loom::SkinnedGltfAnimation* animation, float time,
                  std::vector<glm::mat4>& joint_matrices) {
    const size_t node_count = data.nodes.size();
    std::vector<glm::vec3> translations(node_count);
    std::vector<glm::quat> rotations(node_count);
    std::vector<glm::vec3> scales(node_count);
    for (size_t index = 0; index < node_count; ++index) {
        translations[index] = data.nodes[index].translation;
        rotations[index] = data.nodes[index].rotation;
        scales[index] = data.nodes[index].scale;
    }

    if (animation != nullptr) {
        for (const loom::SkinnedGltfSampler& sampler : animation->samplers) {
            if (sampler.node < 0 ||
                static_cast<size_t>(sampler.node) >= node_count) {
                continue;
            }
            if (sampler.path == loom::SkinnedGltfPath::Translation) {
                translations[static_cast<size_t>(sampler.node)] =
                    glm::vec3(sampleVector(sampler, time));
            } else if (sampler.path == loom::SkinnedGltfPath::Rotation) {
                rotations[static_cast<size_t>(sampler.node)] =
                    sampleRotation(sampler, time);
            } else {
                scales[static_cast<size_t>(sampler.node)] =
                    glm::vec3(sampleVector(sampler, time));
            }
        }
    }

    std::vector<std::vector<int>> children(node_count);
    std::vector<int> roots;
    for (size_t index = 0; index < node_count; ++index) {
        const int parent = data.nodes[index].parent;
        if (parent >= 0 && static_cast<size_t>(parent) < node_count) {
            children[static_cast<size_t>(parent)].push_back(
                static_cast<int>(index));
        } else {
            roots.push_back(static_cast<int>(index));
        }
    }

    std::vector<glm::mat4> world(node_count, glm::mat4(1.0f));
    std::function<void(int, const glm::mat4&)> visit =
        [&](int index, const glm::mat4& parent) {
            const loom::SkinnedGltfNode& node =
                data.nodes[static_cast<size_t>(index)];
            glm::mat4 local = node.matrix;
            if (!node.has_matrix) {
                local = glm::translate(
                    glm::mat4(1.0f),
                    translations[static_cast<size_t>(index)]);
                local = local * glm::mat4_cast(
                    rotations[static_cast<size_t>(index)]);
                local = local * glm::scale(
                    glm::mat4(1.0f),
                    scales[static_cast<size_t>(index)]);
            }
            world[static_cast<size_t>(index)] = parent * local;
            for (int child : children[static_cast<size_t>(index)]) {
                visit(child, world[static_cast<size_t>(index)]);
            }
        };
    for (int root : roots) {
        visit(root, glm::mat4(1.0f));
    }

    joint_matrices.assign(data.joints.size(), glm::mat4(1.0f));
    for (size_t joint = 0; joint < data.joints.size(); ++joint) {
        const int node = data.joints[joint];
        if (node < 0 || static_cast<size_t>(node) >= world.size()) {
            continue;
        }
        joint_matrices[joint] =
            world[static_cast<size_t>(node)] *
            data.inverse_bind_matrices[joint];
    }
}

loom::BoundingBox skinnedBounds(const loom::SkinnedGltfData& data,
                                const std::vector<glm::mat4>& joints) {
    loom::BoundingBox bounds;
    const size_t stride = data.mesh.layout.stride;
    const size_t count = data.mesh.vertex_data.size() / stride;
    for (size_t index = 0; index < count; ++index) {
        const std::byte* vertex =
            data.mesh.vertex_data.data() + index * stride;
        glm::vec3 position;
        std::memcpy(&position.x, vertex, 4);
        std::memcpy(&position.y, vertex + 4, 4);
        std::memcpy(&position.z, vertex + 8, 4);
        const std::byte* joint_data = vertex + 32;
        const std::byte* weight_data = vertex + 36;
        glm::mat4 skin(0.0f);
        for (int component = 0; component < 4; ++component) {
            const uint8_t joint =
                static_cast<uint8_t>(joint_data[component]);
            float weight = 0.0f;
            std::memcpy(&weight, weight_data + component * 4, 4);
            if (joint < joints.size()) {
                skin += weight * joints[joint];
            }
        }
        const glm::vec4 world = skin * glm::vec4(position, 1.0f);
        bounds.min = glm::min(bounds.min, glm::vec3(world));
        bounds.max = glm::max(bounds.max, glm::vec3(world));
    }
    return bounds;
}

}  // namespace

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
