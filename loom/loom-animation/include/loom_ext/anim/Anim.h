#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <loom/Error.h>

#include <loom_ext/Export.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace loom::anim {

enum class AnimationPath : uint8_t {
    Translation,
    Rotation,
    Scale,
};

enum class AnimationInterpolation : uint8_t {
    Step,
    Linear,
};

enum class AnimationErrorCode : uint8_t {
    EmptySampler,
    DataSizeMismatch,
    UnsortedTimes,
    InvalidTarget,
    InvalidDuration,
    PoseSizeMismatch,
};

struct AnimationError {
    AnimationErrorCode code;
    std::string        message;
};

// One typed animation track. Values are stored as vec4 for all paths so glTF
// translation/rotation/scale data can share one representation.
class LOOM_ANIM_API AnimationSampler {
public:
    AnimationSampler() = default;
    AnimationSampler(int target, AnimationPath path,
                     AnimationInterpolation interpolation,
                     std::vector<float> times,
                     std::vector<glm::vec4> values);

    int target() const noexcept;
    AnimationPath path() const noexcept;
    AnimationInterpolation interpolation() const noexcept;
    const std::vector<float>& times() const noexcept;
    const std::vector<glm::vec4>& values() const noexcept;

    float duration() const noexcept;
    bool empty() const noexcept;

    loom::Expected<void, AnimationError> validate() const;

    // These remain valid for malformed samplers by returning a safe fallback;
    // call validate() when the caller needs to distinguish bad input.
    glm::vec4 sampleVector(float time) const;
    glm::quat sampleRotation(float time) const;

private:
    int                    target_ = -1;
    AnimationPath          path_ = AnimationPath::Translation;
    AnimationInterpolation interpolation_ = AnimationInterpolation::Linear;
    std::vector<float>     times_;
    std::vector<glm::vec4> values_;
};

// A pose with one translation/rotation/scale per node. The three arrays always
// have the same size.
class LOOM_ANIM_API AnimationPose {
public:
    AnimationPose() = default;
    explicit AnimationPose(size_t node_count);

    size_t nodeCount() const noexcept;
    bool empty() const noexcept;

    void resize(size_t node_count);
    void reset();

    glm::vec3& translation(size_t index);
    glm::quat& rotation(size_t index);
    glm::vec3& scale(size_t index);

    const glm::vec3& translation(size_t index) const;
    const glm::quat& rotation(size_t index) const;
    const glm::vec3& scale(size_t index) const;

    static loom::Expected<AnimationPose, AnimationError> blend(
        const AnimationPose& a, const AnimationPose& b, float weight);

private:
    std::vector<glm::vec3> translations_;
    std::vector<glm::quat> rotations_;
    std::vector<glm::vec3> scales_;
};

class LOOM_ANIM_API AnimationClip {
public:
    AnimationClip() = default;
    AnimationClip(std::string name, float duration,
                  std::vector<AnimationSampler> samplers = {});

    const std::string& name() const noexcept;
    float duration() const noexcept;
    size_t nodeCount() const noexcept;
    bool empty() const noexcept;
    const std::vector<AnimationSampler>& samplers() const noexcept;

    loom::Expected<void, AnimationError> validate() const;

    loom::Expected<AnimationPose, AnimationError> evaluate(
        float time, const AnimationPose& base) const;
    loom::Expected<AnimationPose, AnimationError> evaluate(
        float time, size_t node_count) const;
    loom::Expected<void, AnimationError> apply(float time,
                                               AnimationPose& pose) const;

private:
    std::string                 name_;
    float                       duration_ = 0.0f;
    std::vector<AnimationSampler> samplers_;
};

// Small stateful player for a single clip. It owns the clip and both the base
// pose and the evaluated pose.
class LOOM_ANIM_API AnimationPlayer {
public:
    AnimationPlayer() = default;
    explicit AnimationPlayer(AnimationClip clip);

    void setClip(AnimationClip clip);
    const AnimationClip& clip() const noexcept;

    void setBasePose(AnimationPose pose);
    const AnimationPose& pose() const noexcept;

    void play() noexcept;
    void pause() noexcept;
    void stop();

    bool playing() const noexcept;
    void setLoop(bool loop) noexcept;
    bool loop() const noexcept;

    loom::Expected<void, AnimationError> setTime(float seconds);
    float time() const noexcept;
    float duration() const noexcept;

    loom::Expected<void, AnimationError> evaluate();
    loom::Expected<void, AnimationError> update(float delta_seconds);

private:
    AnimationClip clip_;
    AnimationPose base_;
    AnimationPose pose_;
    float         time_ = 0.0f;
    bool          playing_ = false;
    bool          loop_ = true;
};

}  // namespace loom::anim
