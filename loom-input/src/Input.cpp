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

const Action* ActionMap::find(std::string_view name) const noexcept {
    for (const Action& action : actions_) {
        if (action.name == name) {
            return &action;
        }
    }
    return nullptr;
}

ActionState ActionMap::state(std::string_view name,
                             const Window& window) const noexcept {
    return state(name, InputSnapshot::capture(window));
}

ActionState ActionMap::state(std::string_view name,
                             const InputSnapshot& snapshot) const noexcept {
    return ActionEvaluator(*this).state(name, snapshot);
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

}  // namespace loom::input
