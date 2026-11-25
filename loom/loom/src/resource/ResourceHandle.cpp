#include <loom/ResourceHandle.h>

#include <loom/internal/ResourceManager.h>
#include <loom/policy/LifetimePolicy.h>

#include <utility>

namespace loom::detail {

LifetimeHandle acquireLifetimeHandle(
    const std::weak_ptr<ResourceManager>& manager) {
    const std::shared_ptr<ResourceManager> locked = manager.lock();
    if (locked == nullptr) {
        return {};
    }

    LifetimePolicy* policy = locked->lifetimePolicy();
    if (policy == nullptr) {
        return {};
    }

    auto token = policy->acquire();
    if (!token) {
        return {};
    }
    return LifetimeHandle{*token, true};
}

Expected<void, Error> retireLifetimeHandle(
    const std::weak_ptr<ResourceManager>& manager, LifetimeHandle handle,
    std::function<void()> deleter, bool defer_manual) {
    const std::shared_ptr<ResourceManager> locked = manager.lock();
    if (locked == nullptr) {
        // The renderer is already gone; free the host object directly. GPU
        // destroy callbacks capture a weak context and become no-ops.
        if (deleter) {
            deleter();
        }
        return {};
    }

    if (handle.managed) {
        LifetimePolicy* policy = locked->lifetimePolicy();
        if (policy != nullptr) {
            if (defer_manual && !policy->isAutomatic()) {
                locked->deferRetirement(handle.token, std::move(deleter));
                return {};
            }

            auto retired = policy->retire(
                handle.token, locked->deletionQueue(), deleter);
            if (retired) {
                return {};
            }
        }
    }

    if (deleter) {
        locked->deletionQueue().push(locked->currentRetireValue(),
                                     std::move(deleter));
    }
    return {};
}

}  // namespace loom::detail
