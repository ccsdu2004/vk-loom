#pragma once

#include <loom/Window.h>

#include <cstdint>
#include <string>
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

}  // namespace loom::input
