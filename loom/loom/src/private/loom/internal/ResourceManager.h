#pragma once

#include <loom/Export.h>

#include <loom/DeletionQueue.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace loom {

class LifetimePolicy;

class LOOM_API ResourceManager : public std::enable_shared_from_this<ResourceManager> {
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

    // Manual lifetime policies leave the retire point to the caller. Resource
    // owners that are released without an explicit retirement are held here
    // until the manager is torn down.
    void deferRetirement(LifetimeToken token,
                         std::function<void()> deleter);

    // Framework-only factory: ownership is transferred to the returned handle.
    template <typename T>
    OwnedResource<T> adopt(T* handle) {
        const std::weak_ptr<ResourceManager> manager = weak_from_this();
        return OwnedResource<T>(manager, handle,
                                [handle] { delete handle; },
                                detail::acquireLifetimeHandle(manager));
    }

private:
    struct DeferredRetirement {
        LifetimeToken         token = kInvalidLifetimeToken;
        std::function<void()> deleter;
    };

    DeletionQueue      deletion_queue_;
    LifetimePolicy*    lifetime_policy_ = nullptr;
    std::mutex         deferred_mutex_;
    std::vector<DeferredRetirement> deferred_retirements_;
};

}  // namespace loom
