#pragma once

#include <glm/gtc/quaternion.hpp>

#include <loom_ext/Export.h>

#include <cstdint>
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

LOOM_ANIM_API glm::vec4 sampleVector(const Sampler& sampler, float time);

LOOM_ANIM_API glm::quat sampleRotation(const Sampler& sampler, float time);

LOOM_ANIM_API void apply(const Clip& clip, float time, Pose& pose);

LOOM_ANIM_API Pose blend(const Pose& a, const Pose& b, float weight);

}  // namespace loom::anim
