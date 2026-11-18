#include <loom_ext/input/Input.h>

#include <utility>

namespace loom::input {

Action& ActionMap::addAction(std::string name) {
    actions_.push_back(Action{std::move(name), {}});
    return actions_.back();
}

void ActionMap::bindKey(std::string_view action, Key key) {
    Action& target = findOrCreate(action);
    target.bindings.push_back(ActionBinding{true, key, MouseButton::Left});
}

void ActionMap::bindMouse(std::string_view action, MouseButton button) {
    Action& target = findOrCreate(action);
    target.bindings.push_back(
        ActionBinding{false, Key::Unknown, button});
}

bool ActionMap::hasAction(std::string_view name) const noexcept {
    return find(name) != nullptr;
}

std::size_t ActionMap::actionCount() const noexcept {
    return actions_.size();
}

ActionState ActionMap::state(std::string_view name,
                             const Window& window) const noexcept {
    const Action* action = find(name);
    if (action == nullptr) {
        return ActionState::Inactive;
    }
    bool held = false;
    bool released = false;
    for (const ActionBinding& binding : action->bindings) {
        const bool down = binding.key_binding
                              ? window.keyState(binding.key).down
                              : mouseButtonState(window, binding.button).down;
        const bool pressed = binding.key_binding
                                 ? window.keyState(binding.key).pressed
                                 : mouseButtonState(window, binding.button)
                                       .pressed;
        const bool was_released =
            binding.key_binding
                ? window.keyState(binding.key).released
                : mouseButtonState(window, binding.button).released;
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

MouseButtonState ActionMap::mouseButtonState(const Window& window,
                                             MouseButton button) noexcept {
    const MouseState& mouse = window.mouseState();
    switch (button) {
        case MouseButton::Left:
            return mouse.left;
        case MouseButton::Right:
            return mouse.right;
        case MouseButton::Middle:
            return mouse.middle;
    }
    return {};
}

Action& ActionMap::findOrCreate(std::string_view name) {
    if (Action* action = find(name)) {
        return *action;
    }
    return addAction(std::string(name));
}

Action* ActionMap::find(std::string_view name) noexcept {
    for (Action& action : actions_) {
        if (action.name == name) {
            return &action;
        }
    }
    return nullptr;
}

const Action* ActionMap::find(std::string_view name) const noexcept {
    for (const Action& action : actions_) {
        if (action.name == name) {
            return &action;
        }
    }
    return nullptr;
}

}  // namespace loom::input
