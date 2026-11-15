#pragma once

#include <loom/LoomImport.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstring>
#include <functional>
#include <vector>

namespace loom::samples {


inline constexpr size_t kMaxJoints = 128;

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

}  // namespace loom::samples
