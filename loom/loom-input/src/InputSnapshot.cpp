#include <loom_ext/input/Input.h>

#include <loom/Window.h>

#include <algorithm>

namespace loom::input {

InputSnapshot InputSnapshot::fromStates(std::span<const KeyState> keys,
                                        const MouseState& mouse) {
    InputSnapshot snapshot;
    const std::size_t count = std::min(keys.size(), snapshot.keys_.size());
    for (std::size_t index = 0; index < count; ++index) {
        snapshot.keys_[index] = keys[index];
    }
    snapshot.mouse_ = mouse;
    return snapshot;
}

InputSnapshot InputSnapshot::capture(const Window& window) {
    InputSnapshot snapshot;
    for (std::size_t index = 0; index < kKeyCount; ++index) {
        snapshot.keys_[index] =
            window.keyState(static_cast<Key>(static_cast<uint16_t>(index)));
    }
    snapshot.mouse_ = window.mouseState();
    return snapshot;
}

KeyState InputSnapshot::keyState(Key key) const noexcept {
    const auto index = static_cast<std::size_t>(key);
    return index < keys_.size() ? keys_[index] : KeyState{};
}

const MouseState& InputSnapshot::mouseState() const noexcept {
    return mouse_;
}

const MouseButtonState& InputSnapshot::mouseButtonState(
    MouseButton button) const noexcept {
    switch (button) {
        case MouseButton::Left:
            return mouse_.left;
        case MouseButton::Right:
            return mouse_.right;
        case MouseButton::Middle:
            return mouse_.middle;
    }
    return mouse_.left;
}

}  // namespace loom::input
