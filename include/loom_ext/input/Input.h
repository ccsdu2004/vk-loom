#pragma once

#include <loom/Window.h>

#include <loom_ext/Export.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace loom::input {

enum class MouseButton : uint8_t { Left, Right, Middle };
enum class ActionState : uint8_t { Inactive, Pressed, Held, Released };

struct ActionBinding {
    bool        key_binding = true;
    Key         key = Key::Unknown;
    MouseButton button = MouseButton::Left;
};

struct Action {
    std::string                name;
    std::vector<ActionBinding> bindings;
};

class LOOM_INPUT_API ActionMap {
public:
    Action& addAction(std::string name) {
        actions_.push_back(Action{std::move(name), {}});
        return actions_.back();
    }

    void bindKey(std::string_view action, Key key) {
        Action& target = findOrCreate(action);
        target.bindings.push_back(ActionBinding{true, key, MouseButton::Left});
    }

    void bindMouse(std::string_view action, MouseButton button) {
        Action& target = findOrCreate(action);
        target.bindings.push_back(
            ActionBinding{false, Key::Unknown, button});
    }

    bool hasAction(std::string_view name) const noexcept {
        return find(name) != nullptr;
    }

    std::size_t actionCount() const noexcept { return actions_.size(); }

    ActionState state(std::string_view name,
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

private:
    static MouseButtonState mouseButtonState(const Window& window,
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

    Action& findOrCreate(std::string_view name) {
        if (Action* action = find(name)) {
            return *action;
        }
        return addAction(std::string(name));
    }

    Action* find(std::string_view name) noexcept {
        for (Action& action : actions_) {
            if (action.name == name) {
                return &action;
            }
        }
        return nullptr;
    }

    const Action* find(std::string_view name) const noexcept {
        for (const Action& action : actions_) {
            if (action.name == name) {
                return &action;
            }
        }
        return nullptr;
    }

    std::vector<Action> actions_;
};

}  // namespace loom::input
