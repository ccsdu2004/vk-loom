#pragma once

#include <functional>
#include <utility>
#include <vector>

namespace loom::ui {

/// Minimal multicast signal used by interactive widgets. Upstream uwe::ui
/// uses sigslot; keeping the same connect/emit shape here avoids pulling
/// that dependency into loom.
template <typename... Args>
class Signal {
public:
    using Slot = std::function<void(Args...)>;

    void connect(Slot slot) {
        if (slot) {
            slots_.push_back(std::move(slot));
        }
    }

    void disconnect_all() { slots_.clear(); }

    void emit(Args... args) const {
        for (const Slot& slot : slots_) {
            if (slot) {
                slot(args...);
            }
        }
    }

    explicit operator bool() const noexcept { return !slots_.empty(); }

private:
    std::vector<Slot> slots_;
};

}  // namespace loom::ui
