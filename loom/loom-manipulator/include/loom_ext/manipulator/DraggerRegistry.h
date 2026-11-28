#pragma once

#include <loom_ext/manipulator/Dragger.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace loom::manipulator {

// Named factory registry for dragger modes. `builtins()` contains the standard
// axis/plane/ring/scale/free draggers; applications can register their own.
class LOOM_MANIPULATOR_API DraggerRegistry {
public:
    using Factory = std::function<std::unique_ptr<Dragger>()>;

    DraggerRegistry();

    void add(std::string name, Factory factory);
    bool contains(std::string_view name) const;
    std::unique_ptr<Dragger> create(std::string_view name) const;

    static DraggerRegistry& builtins();

private:
    std::unordered_map<std::string, Factory> factories_;
};

}  // namespace loom::manipulator

