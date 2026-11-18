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
    Action& addAction(std::string name);

    void bindKey(std::string_view action, Key key);

    void bindMouse(std::string_view action, MouseButton button);

    bool hasAction(std::string_view name) const noexcept;

    std::size_t actionCount() const noexcept;

    ActionState state(std::string_view name,
                      const Window& window) const noexcept;

private:
    static MouseButtonState mouseButtonState(const Window& window,
                                             MouseButton button) noexcept;

    Action& findOrCreate(std::string_view name);

    Action* find(std::string_view name) noexcept;

    const Action* find(std::string_view name) const noexcept;

    std::vector<Action> actions_;
};

}  // namespace loom::input
