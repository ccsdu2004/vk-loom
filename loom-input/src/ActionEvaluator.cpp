#include <loom_ext/input/ActionEvaluator.h>

#include <loom_ext/input/ActionMap.h>
#include <loom_ext/input/InputSnapshot.h>

namespace loom::input {

ActionState ActionEvaluator::state(std::string_view name,
                                   const InputSnapshot& snapshot) const
    noexcept {
    if (map_ == nullptr) {
        return ActionState::Inactive;
    }
    const Action* action = map_->find(name);
    if (action == nullptr) {
        return ActionState::Inactive;
    }
    bool held = false;
    bool released = false;
    for (const ActionBinding& binding : action->bindings) {
        const KeyState key =
            binding.key_binding ? snapshot.keyState(binding.key) : KeyState{};
        const MouseButtonState mouse =
            binding.key_binding
                ? MouseButtonState{}
                : snapshot.mouseButtonState(binding.button);
        const bool down = binding.key_binding ? key.down : mouse.down;
        const bool pressed = binding.key_binding ? key.pressed : mouse.pressed;
        const bool was_released =
            binding.key_binding ? key.released : mouse.released;
        if (pressed) {
            return ActionState::Pressed;
        }
        held = held || down;
        released = released || was_released;
    }
    if (held) {
        return ActionState::Held;
    }
    return released ? ActionState::Released : ActionState::Inactive;
}

}  // namespace loom::input
