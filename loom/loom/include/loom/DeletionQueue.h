#pragma once

#include <loom/Export.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

namespace loom {

class LOOM_API DeletionQueue {
public:
    DeletionQueue();
    ~DeletionQueue();

    DeletionQueue(const DeletionQueue&) = delete;
    DeletionQueue& operator=(const DeletionQueue&) = delete;

    // Uses currentRetireValue() as the retire value.
    void push(std::function<void()> deleter);

    // Destroys only when timeline >= retire_value.
    void push(uint64_t retire_value, std::function<void()> deleter);

    // Processes all entries with retire_value <= gpu_timeline_value.
    void process(uint64_t gpu_timeline_value);

    std::size_t size() const noexcept;

    // Internal glue: set each frame by ResourceManager.
    uint64_t currentRetireValue() const noexcept;
    void setCurrentRetireValue(uint64_t value) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
