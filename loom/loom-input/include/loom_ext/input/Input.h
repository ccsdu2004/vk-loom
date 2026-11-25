#pragma once

#include <loom/Window.h>

#include <loom_ext/Export.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace loom::input {

enum class MouseButton : uint8_t { Left, Right, Middle };
enum class ActionState : uint8_t { Inactive, Pressed, Held, Released };

// A binding matches when every listed key is held and the optional mouse
// button is held. A plain key binding has one key and no button; a combination
// such as Ctrl+S lists both keys. Use ActionMap::bindKey() / bindMouse() to
// create these without hand-assembling the vector.
struct ActionBinding {
    std::vector<Key>          keys;
    std::optional<MouseButton> button;
};

struct Action {
    std::string                name;
    std::vector<ActionBinding> bindings;
};

class ActionMap;

// Immutable copy of the keyboard / mouse state at one poll. Decoupling action
// evaluation from Window lets callers evaluate multiple times per frame, feed
// recorded input to tests, or evaluate on a worker thread.
class LOOM_INPUT_API InputSnapshot {
public:
    static constexpr std::size_t kKeyCount = 348;

    static InputSnapshot capture(const Window& window);

    // Builds a snapshot from caller-provided states. `keys` is indexed by Key
    // value; extra entries are ignored.
    static InputSnapshot fromStates(std::span<const KeyState> keys,
                                    const MouseState& mouse = {});

    KeyState keyState(Key key) const noexcept;
    const MouseState& mouseState() const noexcept;
    const MouseButtonState& mouseButtonState(MouseButton button) const noexcept;

private:
    std::array<KeyState, kKeyCount> keys_{};
    MouseState mouse_{};
};

// Evaluates action state against a captured snapshot. Holds only a reference
// to the map; re-evaluating with a fresh snapshot is cheap.
class LOOM_INPUT_API ActionEvaluator {
public:
    explicit ActionEvaluator(const ActionMap& map) noexcept : map_(&map) {}

    ActionState state(std::string_view name,
                      const InputSnapshot& snapshot) const noexcept;

    const ActionMap& map() const noexcept { return *map_; }

private:
    const ActionMap* map_ = nullptr;
};

// Owns action definitions and their bindings. Evaluation lives in
// ActionEvaluator so the map stays a pure data container.
class LOOM_INPUT_API ActionMap {
public:
    Action& addAction(std::string name);

    // Binds a single key. `modifiers` are additional keys that must be held,
    // enabling combinations such as bindKey("save", Key::S, {Key::LeftControl}).
    void bindKey(std::string_view action, Key key,
                 std::span<const Key> modifiers = {});

    // Binds an arbitrary key chord. All keys must be held.
    void bindKeys(std::string_view action, std::span<const Key> keys);

    // Binds a mouse button with optional keyboard modifiers.
    void bindMouse(std::string_view action, MouseButton button,
                   std::span<const Key> modifiers = {});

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
