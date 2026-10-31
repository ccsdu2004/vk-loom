#include <loom/ResourceHandle.h>

#include <loom/internal/ResourceManager.h>

#include <utility>

namespace loom::detail {

void retireResource(std::weak_ptr<ResourceManager> manager,
                    std::function<void()> deleter) {
    if (auto locked = manager.lock()) {
        locked->deletionQueue().push(locked->currentRetireValue(), std::move(deleter));
    }
}

}  // namespace loom::detail
