#include <loom_ext/anim/Anim.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace loom::anim {
namespace {

glm::quat toQuaternion(const glm::vec4& value) {
    return glm::quat(value.w, value.x, value.y, value.z);
}

AnimationError makeError(AnimationErrorCode code, std::string message) {
    return AnimationError{code, std::move(message)};
}

float sampleAlpha(const std::vector<float>& times, size_t index,
                  float time) {
    const float span = times[index + 1] - times[index];
    return span > 0.0f ? (time - times[index]) / span : 0.0f;
}

}  // namespace

AnimationSampler::AnimationSampler(int target, AnimationPath path,
                                   AnimationInterpolation interpolation,
                                   std::vector<float> times,
                                   std::vector<glm::vec4> values)
    : target_(target),
      path_(path),
      interpolation_(interpolation),
      times_(std::move(times)),
      values_(std::move(values)) {}

int AnimationSampler::target() const noexcept { return target_; }

AnimationPath AnimationSampler::path() const noexcept { return path_; }

AnimationInterpolation AnimationSampler::interpolation() const noexcept {
    return interpolation_;
}

const std::vector<float>& AnimationSampler::times() const noexcept {
    return times_;
}

const std::vector<glm::vec4>& AnimationSampler::values() const noexcept {
    return values_;
}

float AnimationSampler::duration() const noexcept {
    return times_.empty() ? 0.0f : times_.back();
}

bool AnimationSampler::empty() const noexcept {
    return times_.empty() || values_.empty();
}

Expected<void, AnimationError> AnimationSampler::validate() const {
    if (target_ < 0) {
        return makeError(AnimationErrorCode::InvalidTarget,
                         "sampler target must be non-negative");
    }
    if (times_.empty() || values_.empty()) {
        return makeError(AnimationErrorCode::EmptySampler,
                         "sampler times/values must not be empty");
    }
    if (times_.size() != values_.size()) {
        return makeError(AnimationErrorCode::DataSizeMismatch,
                         "sampler times and values must have the same size");
    }
    for (size_t index = 1; index < times_.size(); ++index) {
        if (times_[index] < times_[index - 1]) {
            return makeError(AnimationErrorCode::UnsortedTimes,
                             "sampler times must be sorted");
        }
    }
    return {};
}

glm::vec4 AnimationSampler::sampleVector(float time) const {
    if (empty() || times_.size() != values_.size()) {
        return glm::vec4(0.0f);
    }
    if (time <= times_.front()) {
        return values_.front();
    }
    if (time >= times_.back()) {
        return values_.back();
    }
    const auto next =
        std::upper_bound(times_.begin(), times_.end(), time);
    const size_t index =
        static_cast<size_t>(next - times_.begin()) - 1;
    if (interpolation_ == AnimationInterpolation::Step ||
        index + 1 >= times_.size()) {
        return values_[index];
    }
    return glm::mix(values_[index], values_[index + 1],
                    sampleAlpha(times_, index, time));
}

glm::quat AnimationSampler::sampleRotation(float time) const {
    if (empty() || times_.size() != values_.size()) {
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    if (time <= times_.front()) {
        return toQuaternion(values_.front());
    }
    if (time >= times_.back()) {
        return toQuaternion(values_.back());
    }
    const auto next =
        std::upper_bound(times_.begin(), times_.end(), time);
    const size_t index =
        static_cast<size_t>(next - times_.begin()) - 1;
    if (interpolation_ == AnimationInterpolation::Step ||
        index + 1 >= times_.size()) {
        return toQuaternion(values_[index]);
    }
    return glm::normalize(glm::slerp(
        toQuaternion(values_[index]), toQuaternion(values_[index + 1]),
        sampleAlpha(times_, index, time)));
}

AnimationPose::AnimationPose(size_t node_count) { resize(node_count); }

size_t AnimationPose::nodeCount() const noexcept {
    return translations_.size();
}

bool AnimationPose::empty() const noexcept {
    return translations_.empty();
}

void AnimationPose::resize(size_t node_count) {
    const size_t old_count = translations_.size();
    if (node_count < old_count) {
        translations_.resize(node_count);
        rotations_.resize(node_count);
        scales_.resize(node_count);
        return;
    }
    for (size_t index = old_count; index < node_count; ++index) {
        translations_.push_back(glm::vec3(0.0f));
        rotations_.push_back(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        scales_.push_back(glm::vec3(1.0f));
    }
}

void AnimationPose::reset() {
    for (size_t index = 0; index < nodeCount(); ++index) {
        translations_[index] = glm::vec3(0.0f);
        rotations_[index] = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        scales_[index] = glm::vec3(1.0f);
    }
}

glm::vec3& AnimationPose::translation(size_t index) {
    return translations_[index];
}

glm::quat& AnimationPose::rotation(size_t index) {
    return rotations_[index];
}

glm::vec3& AnimationPose::scale(size_t index) { return scales_[index]; }

const glm::vec3& AnimationPose::translation(size_t index) const {
    return translations_[index];
}

const glm::quat& AnimationPose::rotation(size_t index) const {
    return rotations_[index];
}

const glm::vec3& AnimationPose::scale(size_t index) const {
    return scales_[index];
}

Expected<AnimationPose, AnimationError> AnimationPose::blend(
    const AnimationPose& a, const AnimationPose& b, float weight) {
    if (a.nodeCount() != b.nodeCount()) {
        return makeError(AnimationErrorCode::PoseSizeMismatch,
                         "poses must have the same node count");
    }
    const float alpha = std::clamp(weight, 0.0f, 1.0f);
    AnimationPose result(a.nodeCount());
    for (size_t index = 0; index < a.nodeCount(); ++index) {
        result.translations_[index] =
            glm::mix(a.translations_[index], b.translations_[index], alpha);
        result.rotations_[index] = glm::normalize(
            glm::slerp(a.rotations_[index], b.rotations_[index], alpha));
        result.scales_[index] =
            glm::mix(a.scales_[index], b.scales_[index], alpha);
    }
    return result;
}

AnimationClip::AnimationClip(std::string name, float duration,
                             std::vector<AnimationSampler> samplers)
    : name_(std::move(name)),
      duration_(duration),
      samplers_(std::move(samplers)) {}

const std::string& AnimationClip::name() const noexcept { return name_; }

float AnimationClip::duration() const noexcept { return duration_; }

size_t AnimationClip::nodeCount() const noexcept {
    int maximum = -1;
    for (const AnimationSampler& sampler : samplers_) {
        maximum = std::max(maximum, sampler.target());
    }
    return maximum < 0 ? 0 : static_cast<size_t>(maximum + 1);
}

bool AnimationClip::empty() const noexcept { return samplers_.empty(); }

const std::vector<AnimationSampler>& AnimationClip::samplers() const noexcept {
    return samplers_;
}

Expected<void, AnimationError> AnimationClip::validate() const {
    if (duration_ < 0.0f || !std::isfinite(duration_)) {
        return makeError(AnimationErrorCode::InvalidDuration,
                         "clip duration must be finite and non-negative");
    }
    for (const AnimationSampler& sampler : samplers_) {
        if (auto valid = sampler.validate(); !valid) {
            return valid.error();
        }
    }
    return {};
}

Expected<AnimationPose, AnimationError> AnimationClip::evaluate(
    float time, const AnimationPose& base) const {
    AnimationPose pose = base;
    if (auto applied = apply(time, pose); !applied) {
        return applied.error();
    }
    return pose;
}

Expected<AnimationPose, AnimationError> AnimationClip::evaluate(
    float time, size_t node_count) const {
    return evaluate(time, AnimationPose(node_count));
}

Expected<void, AnimationError> AnimationClip::apply(
    float time, AnimationPose& pose) const {
    if (auto valid = validate(); !valid) {
        return valid.error();
    }
    for (const AnimationSampler& sampler : samplers_) {
        const size_t index = static_cast<size_t>(sampler.target());
        if (index >= pose.nodeCount()) {
            return makeError(AnimationErrorCode::InvalidTarget,
                             "sampler target is outside the pose");
        }
        switch (sampler.path()) {
            case AnimationPath::Translation:
                pose.translation(index) =
                    glm::vec3(sampler.sampleVector(time));
                break;
            case AnimationPath::Rotation:
                pose.rotation(index) = sampler.sampleRotation(time);
                break;
            case AnimationPath::Scale:
                pose.scale(index) = glm::vec3(sampler.sampleVector(time));
                break;
        }
    }
    return {};
}

AnimationPlayer::AnimationPlayer(AnimationClip clip)
    : clip_(std::move(clip)),
      base_(clip_.nodeCount()),
      pose_(base_) {
    (void)evaluate();
}

void AnimationPlayer::setClip(AnimationClip clip) {
    clip_ = std::move(clip);
    base_ = AnimationPose(clip_.nodeCount());
    pose_ = base_;
    time_ = 0.0f;
    playing_ = false;
    (void)evaluate();
}

const AnimationClip& AnimationPlayer::clip() const noexcept { return clip_; }

void AnimationPlayer::setBasePose(AnimationPose pose) {
    base_ = std::move(pose);
    if (base_.nodeCount() != clip_.nodeCount()) {
        base_.resize(clip_.nodeCount());
    }
    pose_ = base_;
}

const AnimationPose& AnimationPlayer::pose() const noexcept { return pose_; }

void AnimationPlayer::play() noexcept { playing_ = true; }

void AnimationPlayer::pause() noexcept { playing_ = false; }

void AnimationPlayer::stop() {
    playing_ = false;
    time_ = 0.0f;
    pose_ = base_;
}

bool AnimationPlayer::playing() const noexcept { return playing_; }

void AnimationPlayer::setLoop(bool loop) noexcept { loop_ = loop; }

bool AnimationPlayer::loop() const noexcept { return loop_; }

Expected<void, AnimationError> AnimationPlayer::setTime(float seconds) {
    time_ = std::clamp(seconds, 0.0f, std::max(0.0f, clip_.duration()));
    return evaluate();
}

float AnimationPlayer::time() const noexcept { return time_; }

float AnimationPlayer::duration() const noexcept { return clip_.duration(); }

Expected<void, AnimationError> AnimationPlayer::evaluate() {
    pose_ = base_;
    return clip_.apply(time_, pose_);
}

Expected<void, AnimationError> AnimationPlayer::update(float delta_seconds) {
    if (!playing_) {
        return {};
    }
    if (delta_seconds < 0.0f || !std::isfinite(delta_seconds)) {
        return makeError(AnimationErrorCode::InvalidDuration,
                         "delta time must be finite and non-negative");
    }
    time_ += delta_seconds;
    const float duration = clip_.duration();
    if (duration > 0.0f) {
        if (loop_) {
            time_ = std::fmod(time_, duration);
        } else if (time_ >= duration) {
            time_ = duration;
            playing_ = false;
        }
    } else {
        time_ = 0.0f;
    }
    return evaluate();
}

}  // namespace loom::anim
