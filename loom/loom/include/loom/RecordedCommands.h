#pragma once

#include <loom/Export.h>

#include <loom/ResourceHandle.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace loom {

// A reusable secondary command buffer. Recording may happen on any thread;
// execution must happen from a pass callback that is outside a render pass
// instance (for example a compute or transfer pass). State is hidden behind
// pimpl so no STL members sit at the ABI boundary (see
// doc/17-LOOM-ABI-POLICY.md §9).
class LOOM_API RecordedCommands {
public:
    RecordedCommands();

    explicit RecordedCommands(std::string name);

    ~RecordedCommands();

    RecordedCommands(const RecordedCommands&) = delete;
    RecordedCommands& operator=(const RecordedCommands&) = delete;

    const std::string& name() const noexcept;

    void* nativeHandle() const noexcept;
    void setNativeHandle(void* native) noexcept;

    void setDestroy(std::function<void()> destroy);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
