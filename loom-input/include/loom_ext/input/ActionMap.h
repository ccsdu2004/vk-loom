#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/input/InputTypes.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace loom::input {

class InputSnapshot;

// Owns action definitions and their bindings. Evaluation lives in
// ActionEvaluator so the map stays a pure data container.
class LOOM_INPUT_API ActionMap {
public:
    Action& addAction(std::string name);

    void bindKey(std::string_view action, Key key);

    void bindMouse(std::string_view action, MouseButton button);

    bool hasAction(std::string_view name) const noexcept;

    std::size_t actionCount() const noexcept;

    const Action* find(std::string_view name) const noexcept;

    const std::vector<Action>& actions() const noexcept { return actions_; }

    // Convenience wrapper kept for source compatibility; captures a snapshot
    // and delegates to ActionEvaluator::state.
    ActionState state(std::string_view name,
                      const Window& window) const noexcept;

    ActionState state(std::string_view name,
                      const InputSnapshot& snapshot) const noexcept;

private:
    Action& findOrCreate(std::string_view name);
    Action* find(std::string_view name) noexcept;

    std::vector<Action> actions_;
};

}  // namespace loom::input
