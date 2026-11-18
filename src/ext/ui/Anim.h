#pragma once

#include <algorithm>
#include <functional>
#include <utility>

namespace loom::ui {

/// Minimal numeric tween ported from uwe::render::NumberTween. Kept private
/// to loom_ui so the UI module has no dependency on the upstream renderer.
template <typename T>
class NumberTween {
public:
    using EasingFunc = std::function<T(float)>;

    explicit NumberTween(T initial = T{}, float duration = 0.3f,
                         EasingFunc easing = nullptr)
        : current_(initial),
          start_(initial),
          target_(initial),
          duration_(std::max(0.05f, duration)),
          easing_(easing ? std::move(easing) : defaultEaseOutCubic) {}

    T current() const noexcept { return current_; }

    void setTarget(T target) {
        if (target == target_) {
            return;
        }
        start_ = current_;
        target_ = target;
        elapsed_ = 0.0f;
        animating_ = true;
    }

    void setImmediate(T value) {
        current_ = value;
        start_ = value;
        target_ = value;
        elapsed_ = 0.0f;
        animating_ = false;
    }

    void setDuration(float seconds) {
        duration_ = std::max(0.05f, seconds);
    }

    void setEasing(EasingFunc easing) { easing_ = std::move(easing); }

    bool isAnimating() const noexcept { return animating_; }

    void update(float dt) {
        if (!animating_) {
            return;
        }
        elapsed_ += dt;
        const float t = std::min(elapsed_ / duration_, 1.0f);
        current_ = start_ + (target_ - start_) * easing_(t);
        if (t >= 1.0f) {
            current_ = target_;
            animating_ = false;
        }
    }

private:
    static T defaultEaseOutCubic(float t) {
        const float eased =
            1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        return static_cast<T>(eased);
    }

    T current_;
    T start_;
    T target_;
    float duration_ = 0.3f;
    float elapsed_ = 0.0f;
    bool animating_ = false;
    EasingFunc easing_;
};

}  // namespace loom::ui
