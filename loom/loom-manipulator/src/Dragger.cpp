#include <loom_ext/manipulator/Dragger.h>

#include <algorithm>
#include <cmath>

namespace loom::manipulator {

TransformTargetCallback::TransformTargetCallback(scene::Transform* target)
    : target_(target) {}

void TransformTargetCallback::setTarget(scene::Transform* target) noexcept {
    target_ = target;
}

scene::Transform* TransformTargetCallback::target() const noexcept {
    return target_;
}

bool TransformTargetCallback::receive(const MotionCommand& command) {
    if (target_ == nullptr) {
        return false;
    }
    if (command.stage == MotionStage::Start || !started_) {
        start_ = *target_;
        started_ = true;
    }
    if (command.stage == MotionStage::Start) {
        return true;
    }

    scene::Transform next = start_;
    if (const auto* translate =
            dynamic_cast<const Translate1DCommand*>(&command)) {
        next.translation += translate->translation;
    } else if (const auto* translate =
                   dynamic_cast<const Translate2DCommand*>(&command)) {
        next.translation += translate->translation;
    } else if (const auto* translate =
                   dynamic_cast<const Translate3DCommand*>(&command)) {
        next.translation += translate->translation;
    } else if (const auto* rotate =
                   dynamic_cast<const Rotate3DCommand*>(&command)) {
        next.rotation = glm::normalize(rotate->rotation * start_.rotation);
    } else if (const auto* scale =
                   dynamic_cast<const Scale1DCommand*>(&command)) {
        const glm::dvec3 axis = glm::normalize(scale->axis);
        glm::dvec3 factor(1.0);
        for (int component = 0; component < 3; ++component) {
            if (std::abs(axis[component]) > 0.9) {
                factor[component] = scale->scale;
            }
        }
        next.scale = start_.scale * factor;
    } else if (const auto* scale =
                   dynamic_cast<const ScaleUniformCommand*>(&command)) {
        next.scale = start_.scale * scale->scale;
    }
    *target_ = next;
    return true;
}

bool Dragger::handle(const PointerInfo& pointer,
                     const scene::Transform& transform) {
    switch (pointer.stage) {
        case PointerStage::Start:
            return begin(pointer, transform);
        case PointerStage::Move:
            return update(pointer);
        case PointerStage::Finish:
            end();
            return true;
    }
    return false;
}

void Dragger::addConstraint(std::shared_ptr<Constraint> constraint) {
    if (constraint) {
        constraints_.push_back(std::move(constraint));
    }
}

void Dragger::clearConstraints() { constraints_.clear(); }

void Dragger::addCallback(std::shared_ptr<DraggerCallback> callback) {
    if (callback) {
        callbacks_.push_back(std::move(callback));
    }
}

void Dragger::clearCallbacks() { callbacks_.clear(); }

bool Dragger::dispatch(MotionCommand& command) {
    for (const auto& constraint : constraints_) {
        if (auto* line = dynamic_cast<Translate1DCommand*>(&command)) {
            constraint->constrain(*line);
        } else if (auto* plane =
                       dynamic_cast<Translate2DCommand*>(&command)) {
            constraint->constrain(*plane);
        } else if (auto* space =
                       dynamic_cast<Translate3DCommand*>(&command)) {
            constraint->constrain(*space);
        } else if (auto* rotate =
                       dynamic_cast<Rotate3DCommand*>(&command)) {
            constraint->constrain(*rotate);
        } else if (auto* scale = dynamic_cast<Scale1DCommand*>(&command)) {
            constraint->constrain(*scale);
        } else if (auto* scale =
                       dynamic_cast<ScaleUniformCommand*>(&command)) {
            constraint->constrain(*scale);
        }
    }

    bool handled = false;
    for (const auto& callback : callbacks_) {
        handled = callback->receive(command) || handled;
    }
    return handled;
}

std::string_view CompositeDragger::name() const noexcept {
    return "CompositeDragger";
}

void CompositeDragger::addDragger(std::unique_ptr<Dragger> dragger) {
    if (dragger) {
        for (const auto& constraint : constraints_) {
            dragger->addConstraint(constraint);
        }
        for (const auto& callback : callbacks_) {
            dragger->addCallback(callback);
        }
        draggers_.push_back(std::move(dragger));
    }
}

void CompositeDragger::clearDraggers() {
    draggers_.clear();
    active_ = nullptr;
}

std::size_t CompositeDragger::draggerCount() const noexcept {
    return draggers_.size();
}

void CompositeDragger::addConstraint(
    std::shared_ptr<Constraint> constraint) {
    Dragger::addConstraint(constraint);
    for (const auto& dragger : draggers_) {
        dragger->addConstraint(constraint);
    }
}

void CompositeDragger::clearConstraints() {
    Dragger::clearConstraints();
    for (const auto& dragger : draggers_) {
        dragger->clearConstraints();
    }
}

void CompositeDragger::addCallback(
    std::shared_ptr<DraggerCallback> callback) {
    Dragger::addCallback(callback);
    for (const auto& dragger : draggers_) {
        dragger->addCallback(callback);
    }
}

void CompositeDragger::clearCallbacks() {
    Dragger::clearCallbacks();
    for (const auto& dragger : draggers_) {
        dragger->clearCallbacks();
    }
}

Hit CompositeDragger::hitTest(const PointerInfo& pointer,
                              const scene::Transform& transform) const {
    for (const auto& dragger : draggers_) {
        Hit hit = dragger->hitTest(pointer, transform);
        if (hit.valid()) {
            return hit;
        }
    }
    return {};
}

bool CompositeDragger::begin(const PointerInfo& pointer,
                             const scene::Transform& transform) {
    active_ = nullptr;
    for (const auto& dragger : draggers_) {
        if (dragger->hitTest(pointer, transform).valid() &&
            dragger->begin(pointer, transform)) {
            active_ = dragger.get();
            return true;
        }
    }
    return false;
}

bool CompositeDragger::update(const PointerInfo& pointer) {
    return active_ != nullptr && active_->update(pointer);
}

void CompositeDragger::end() noexcept {
    if (active_ != nullptr) {
        active_->end();
        active_ = nullptr;
    }
}

}  // namespace loom::manipulator

