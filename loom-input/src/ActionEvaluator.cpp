#include <loom_ext/input/Input.h>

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
        if (binding.keys.empty() && !binding.button.has_value()) {
            continue;
        }

        bool all_down = true;
        bool any_pressed = false;
        bool any_released = false;
        for (Key key : binding.keys) {
            const KeyState state = snapshot.keyState(key);
            all_down = all_down && state.down;
            any_pressed = any_pressed || state.pressed;
            any_released = any_released || state.released;
        }
        if (binding.button.has_value()) {
            const MouseButtonState state =
                snapshot.mouseButtonState(*binding.button);
            all_down = all_down && state.down;
            any_pressed = any_pressed || state.pressed;
            any_released = any_released || state.released;
        }

        if (all_down && any_pressed) {
            return ActionState::Pressed;
        }
        held = held || all_down;
        released = released || any_released;
    }
    if (held) {
        return ActionState::Held;
    }
    return released ? ActionState::Released : ActionState::Inactive;
}

}  // namespace loom::input
