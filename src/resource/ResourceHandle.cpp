#include <loom/ResourceHandle.h>

#include <loom/internal/ResourceManager.h>
#include <loom/policy/LifetimePolicy.h>

#include <utility>

namespace loom::detail {

void retireResource(std::weak_ptr<ResourceManager> manager,
                    std::function<void()> deleter) {
    auto locked = manager.lock();
    if (locked == nullptr) {
        // The renderer is already gone; free the host object directly. GPU
        // destroy callbacks capture a weak context and become no-ops.
        if (deleter) {
            deleter();
        }
        return;
    }

    if (LifetimePolicy* policy = locked->lifetimePolicy()) {
        auto token = policy->acquire();
        if (token) {
            auto retired =
                policy->retire(*token, locked->deletionQueue(), deleter);
            if (retired) {
                return;
            }
        }
    }

    locked->deletionQueue().push(locked->currentRetireValue(),
                                 std::move(deleter));
}

}  // namespace loom::detail
