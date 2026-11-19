#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/input/InputTypes.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace loom::input {

// Immutable copy of the keyboard / mouse state at one poll. Decoupling action
// evaluation from Window lets callers evaluate multiple times per frame, feed
// recorded input to tests, or evaluate on a worker thread.
class LOOM_INPUT_API InputSnapshot {
public:
    static constexpr std::size_t kKeyCount = 348;

    static InputSnapshot capture(const Window& window);

    KeyState keyState(Key key) const noexcept;
    const MouseState& mouseState() const noexcept;
    const MouseButtonState& mouseButtonState(MouseButton button) const noexcept;

private:
    std::array<KeyState, kKeyCount> keys_{};
    MouseState mouse_{};
};

}  // namespace loom::input
