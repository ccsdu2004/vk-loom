#pragma once

#include <loom/LoomImport.h>
#include <loom_ext/anim/Anim.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstring>
#include <functional>
#include <utility>
#include <vector>

namespace loom::samples {


inline constexpr size_t kMaxJoints = 128;

inline loom::anim::AnimationClip makeAnimationClip(
    const loom::SkinnedGltfAnimation& source) {
    std::vector<loom::anim::AnimationSampler> samplers;
    samplers.reserve(source.samplers.size());
    for (const loom::SkinnedGltfSampler& sampler : source.samplers) {
        loom::anim::AnimationPath path =
            loom::anim::AnimationPath::Translation;
        if (sampler.path == loom::SkinnedGltfPath::Rotation) {
            path = loom::anim::AnimationPath::Rotation;
        } else if (sampler.path == loom::SkinnedGltfPath::Scale) {
            path = loom::anim::AnimationPath::Scale;
        }
        samplers.emplace_back(
            sampler.node, path,
            sampler.step ? loom::anim::AnimationInterpolation::Step
                         : loom::anim::AnimationInterpolation::Linear,
            sampler.times, sampler.values);
    }
    return loom::anim::AnimationClip(source.name, source.duration,
                                     std::move(samplers));
}

inline void evaluateSkin(const loom::SkinnedGltfData& data,
                  const loom::anim::AnimationClip* animation, float time,
                  std::vector<glm::mat4>& joint_matrices) {
    const size_t node_count = data.nodes.size();
    loom::anim::AnimationPose pose(node_count);
    for (size_t index = 0; index < node_count; ++index) {
        pose.translation(index) = data.nodes[index].translation;
        pose.rotation(index) = data.nodes[index].rotation;
        pose.scale(index) = data.nodes[index].scale;
    }
    if (animation != nullptr) {
        if (auto evaluated = animation->evaluate(time, pose); evaluated) {
            pose = std::move(*evaluated);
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
                    pose.translation(index));
                local = local * glm::mat4_cast(
                    pose.rotation(index));
                local = local * glm::scale(
                    glm::mat4(1.0f),
                    pose.scale(index));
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

inline loom::BoundingBox skinnedBounds(const loom::SkinnedGltfData& data,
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
