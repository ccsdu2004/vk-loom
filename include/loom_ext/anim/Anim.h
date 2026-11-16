#pragma once

#include <glm/gtc/quaternion.hpp>

#include <loom_ext/Export.h>

#include <algorithm>
#include <string>
#include <vector>

namespace loom::anim {

enum class Path : uint8_t { Translation, Rotation, Scale };

struct Sampler {
    int                    target = -1;
    Path                   path = Path::Translation;
    bool                   step = false;
    std::vector<float>     times;
    std::vector<glm::vec4> values;
};

struct Clip {
    std::string          name;
    float                duration = 0.0f;
    std::vector<Sampler> samplers;
};

struct Pose {
    std::vector<glm::vec3> translations;
    std::vector<glm::quat> rotations;
    std::vector<glm::vec3> scales;
};

LOOM_ANIM_API inline glm::vec4 sampleVector(const Sampler& sampler, float time) {
    if (sampler.times.empty() || sampler.values.empty()) {
        return glm::vec4(0.0f);
    }
    if (time <= sampler.times.front()) {
        return sampler.values.front();
    }
    if (time >= sampler.times.back()) {
        return sampler.values.back();
    }
    const auto next = std::upper_bound(sampler.times.begin(),
                                       sampler.times.end(), time);
    const size_t index =
        static_cast<size_t>(next - sampler.times.begin()) - 1;
    if (sampler.step || index + 1 >= sampler.times.size()) {
        return sampler.values[index];
    }
    const float span = sampler.times[index + 1] - sampler.times[index];
    const float alpha = span > 0.0f ? (time - sampler.times[index]) / span
                                    : 0.0f;
    return glm::mix(sampler.values[index], sampler.values[index + 1],
                    alpha);
}

LOOM_ANIM_API inline glm::quat sampleRotation(const Sampler& sampler, float time) {
    if (sampler.times.empty() || sampler.values.empty()) {
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    const auto toQuat = [](const glm::vec4& value) {
        return glm::quat(value.w, value.x, value.y, value.z);
    };
    if (time <= sampler.times.front()) {
        return toQuat(sampler.values.front());
    }
    if (time >= sampler.times.back()) {
        return toQuat(sampler.values.back());
    }
    const auto next = std::upper_bound(sampler.times.begin(),
                                       sampler.times.end(), time);
    const size_t index =
        static_cast<size_t>(next - sampler.times.begin()) - 1;
    if (sampler.step || index + 1 >= sampler.times.size()) {
        return toQuat(sampler.values[index]);
    }
    const float span = sampler.times[index + 1] - sampler.times[index];
    const float alpha = span > 0.0f ? (time - sampler.times[index]) / span
                                    : 0.0f;
    return glm::normalize(glm::slerp(toQuat(sampler.values[index]),
                                    toQuat(sampler.values[index + 1]),
                                    alpha));
}

LOOM_ANIM_API inline void apply(const Clip& clip, float time, Pose& pose) {
    for (const Sampler& sampler : clip.samplers) {
        if (sampler.target < 0 ||
            static_cast<size_t>(sampler.target) >= pose.translations.size()) {
            continue;
        }
        const size_t index = static_cast<size_t>(sampler.target);
        switch (sampler.path) {
            case Path::Translation:
                pose.translations[index] =
                    glm::vec3(sampleVector(sampler, time));
                break;
            case Path::Rotation:
                pose.rotations[index] = sampleRotation(sampler, time);
                break;
            case Path::Scale:
                pose.scales[index] = glm::vec3(sampleVector(sampler, time));
                break;
        }
    }
}

LOOM_ANIM_API inline Pose blend(const Pose& a, const Pose& b, float weight) {
    Pose result = a;
    const size_t count = std::min({a.translations.size(),
                                   b.translations.size(),
                                   a.rotations.size(), b.rotations.size(),
                                   a.scales.size(), b.scales.size()});
    for (size_t i = 0; i < count; ++i) {
        result.translations[i] =
            glm::mix(a.translations[i], b.translations[i], weight);
        result.rotations[i] =
            glm::normalize(glm::slerp(a.rotations[i], b.rotations[i],
                                      weight));
        result.scales[i] = glm::mix(a.scales[i], b.scales[i], weight);
    }
    return result;
}

}  // namespace loom::anim
