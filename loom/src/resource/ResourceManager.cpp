#include <loom/internal/ResourceManager.h>

#include <limits>
#include <utility>
#include <vector>

namespace loom {

ResourceManager::~ResourceManager() {
    std::vector<DeferredRetirement> deferred;
    {
        std::lock_guard<std::mutex> lock(deferred_mutex_);
        deferred.swap(deferred_retirements_);
    }

    for (DeferredRetirement& entry : deferred) {
        if (lifetime_policy_ != nullptr) {
            auto retired = lifetime_policy_->retire(
                entry.token, deletion_queue_, entry.deleter);
            if (retired) {
                continue;
            }
        }
        if (entry.deleter) {
            deletion_queue_.push(deletion_queue_.currentRetireValue(),
                                 std::move(entry.deleter));
        }
    }
    deletion_queue_.process(std::numeric_limits<uint64_t>::max());
}

void ResourceManager::deferRetirement(LifetimeToken token,
                                      std::function<void()> deleter) {
    std::lock_guard<std::mutex> lock(deferred_mutex_);
    deferred_retirements_.push_back(
        DeferredRetirement{token, std::move(deleter)});
}

}  // namespace loom
