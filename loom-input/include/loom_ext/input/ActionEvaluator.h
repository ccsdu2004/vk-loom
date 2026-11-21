#pragma once

#include <loom_ext/Export.h>
#include <loom_ext/input/InputTypes.h>

#include <string_view>

namespace loom::input {

class ActionMap;
class InputSnapshot;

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

}  // namespace loom::input
