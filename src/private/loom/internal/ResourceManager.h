#pragma once

#include <loom/DeletionQueue.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <memory>

namespace loom {

class LifetimePolicy;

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

    // Framework-only: the policy outlives this manager while a Renderer owns
    // both. Resource retirement is routed through it when present.
    void setLifetimePolicy(LifetimePolicy* policy) noexcept {
        lifetime_policy_ = policy;
    }
    LifetimePolicy* lifetimePolicy() const noexcept {
        return lifetime_policy_;
    }

    // Framework-only factory: ownership is transferred to the returned handle.
    template <typename T>
    OwnedResource<T> adopt(T* handle) {
        return OwnedResource<T>(weak_from_this(), handle, [handle] { delete handle; });
    }

private:
    DeletionQueue      deletion_queue_;
    LifetimePolicy*    lifetime_policy_ = nullptr;
};

}  // namespace loom
