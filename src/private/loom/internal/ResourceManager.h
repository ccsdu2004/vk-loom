#pragma once

#include <loom/DeletionQueue.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <memory>

namespace loom {

class ResourceManager : public std::enable_shared_from_this<ResourceManager> {
public:
    ResourceManager() = default;
    ~ResourceManager();

    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    DeletionQueue& deletionQueue() noexcept { return deletion_queue_; }
    uint64_t currentRetireValue() const noexcept {
        return deletion_queue_.currentRetireValue();
    }
    void setCurrentRetireValue(uint64_t value) noexcept {
        deletion_queue_.setCurrentRetireValue(value);
    }

    // Framework-only factory: ownership is transferred to the returned handle.
    template <typename T>
    OwnedResource<T> adopt(T* handle) {
        return OwnedResource<T>(weak_from_this(), handle, [handle] { delete handle; });
    }

private:
    DeletionQueue deletion_queue_;
};

}  // namespace loom
