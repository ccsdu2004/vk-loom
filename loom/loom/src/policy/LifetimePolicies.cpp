#include <loom/policy/LifetimePolicy.h>

#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace loom {
namespace {

class LifetimeTokenTracker {
public:
    Expected<LifetimeToken, Error> acquire() {
        std::lock_guard<std::mutex> lock(mutex_);
        LifetimeToken token = next_token_++;
        live_tokens_.insert(token);
        return token;
    }

    Expected<void, Error> retire(LifetimeToken token,
                                 std::function<void()> deleter,
                                 DeletionQueue& deletion_queue) {
        std::function<void()> pending;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = live_tokens_.find(token);
            if (it == live_tokens_.end()) {
                return Error{Error::Code::InvalidLifetimeToken,
                             "LifetimePolicy::retire: unknown or already "
                             "retired token"};
            }

            live_tokens_.erase(it);
            if (deleter) {
                pending = std::move(deleter);
            }
        }

        if (pending) {
            deletion_queue.push(std::move(pending));
        }
        return {};
    }

    void collectGarbage(DeletionQueue& deletion_queue,
                        uint64_t gpu_timeline_value) {
        deletion_queue.process(gpu_timeline_value);
    }

private:
    std::mutex mutex_;
    LifetimeToken next_token_ = 1;
    std::unordered_set<LifetimeToken> live_tokens_;
};

class AutoLifetimePolicy final : public LifetimePolicy {
public:
    const char* name() const noexcept override;
    bool isAutomatic() const noexcept override;
    Expected<LifetimeToken, Error> acquire() override;
    Expected<void, Error> retire(LifetimeToken token,
                                 DeletionQueue& deletion_queue,
                                 std::function<void()> deleter) override;
    void collectGarbage(DeletionQueue& deletion_queue,
                        uint64_t gpu_timeline_value) override;

private:
    LifetimeTokenTracker tracker_;
};

class ManualLifetimePolicy final : public LifetimePolicy {
public:
    const char* name() const noexcept override;
    Expected<LifetimeToken, Error> acquire() override;
    Expected<void, Error> retire(LifetimeToken token,
                                 DeletionQueue& deletion_queue,
                                 std::function<void()> deleter) override;
    void collectGarbage(DeletionQueue& deletion_queue,
                        uint64_t gpu_timeline_value) override;

private:
    LifetimeTokenTracker tracker_;
};

const char* AutoLifetimePolicy::name() const noexcept {
    return "AutoLifetimePolicy";
}

bool AutoLifetimePolicy::isAutomatic() const noexcept { return true; }

Expected<LifetimeToken, Error> AutoLifetimePolicy::acquire() {
    return tracker_.acquire();
}

Expected<void, Error> AutoLifetimePolicy::retire(
    LifetimeToken token, DeletionQueue& deletion_queue,
    std::function<void()> deleter) {
    return tracker_.retire(token, std::move(deleter), deletion_queue);
}

void AutoLifetimePolicy::collectGarbage(DeletionQueue& deletion_queue,
                                        uint64_t gpu_timeline_value) {
    tracker_.collectGarbage(deletion_queue, gpu_timeline_value);
}

const char* ManualLifetimePolicy::name() const noexcept {
    return "ManualLifetimePolicy";
}

Expected<LifetimeToken, Error> ManualLifetimePolicy::acquire() {
    return tracker_.acquire();
}

Expected<void, Error> ManualLifetimePolicy::retire(
    LifetimeToken token, DeletionQueue& deletion_queue,
    std::function<void()> deleter) {
    return tracker_.retire(token, std::move(deleter), deletion_queue);
}

void ManualLifetimePolicy::collectGarbage(DeletionQueue& deletion_queue,
                                          uint64_t gpu_timeline_value) {
    tracker_.collectGarbage(deletion_queue, gpu_timeline_value);
}

class RefCountLifetimePolicy final : public LifetimePolicy {
public:
    const char* name() const noexcept override;
    Expected<LifetimeToken, Error> acquire() override;
    Expected<void, Error> retire(LifetimeToken token,
                                 DeletionQueue& deletion_queue,
                                 std::function<void()> deleter) override;
    Expected<void, Error> retain(LifetimeToken token) override;
    Expected<void, Error> release(LifetimeToken token,
                                  DeletionQueue& deletion_queue,
                                  std::function<void()> deleter) override;
    void collectGarbage(DeletionQueue& deletion_queue,
                        uint64_t gpu_timeline_value) override;

private:
    std::mutex mutex_;
    LifetimeToken next_token_ = 1;
    std::unordered_map<LifetimeToken, uint32_t> reference_counts_;
};

const char* RefCountLifetimePolicy::name() const noexcept {
    return "RefCountLifetimePolicy";
}

Expected<LifetimeToken, Error> RefCountLifetimePolicy::acquire() {
    std::lock_guard<std::mutex> lock(mutex_);
    const LifetimeToken token = next_token_++;
    reference_counts_.emplace(token, 1);
    return token;
}

Expected<void, Error> RefCountLifetimePolicy::retire(
    LifetimeToken token, DeletionQueue& deletion_queue,
    std::function<void()> deleter) {
    return release(token, deletion_queue, std::move(deleter));
}

Expected<void, Error> RefCountLifetimePolicy::retain(LifetimeToken token) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto found = reference_counts_.find(token);
    if (found == reference_counts_.end()) {
        return Error{Error::Code::InvalidLifetimeToken,
                     "LifetimePolicy::retain: unknown or already retired "
                     "token"};
    }
    ++found->second;
    return {};
}

Expected<void, Error> RefCountLifetimePolicy::release(
    LifetimeToken token, DeletionQueue& deletion_queue,
    std::function<void()> deleter) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto found = reference_counts_.find(token);
        if (found == reference_counts_.end()) {
            return Error{Error::Code::InvalidLifetimeToken,
                         "LifetimePolicy::release: unknown or already "
                         "retired token"};
        }
        if (--found->second > 0) {
            return {};
        }
        reference_counts_.erase(found);
    }

    if (deleter) {
        deletion_queue.push(std::move(deleter));
    }
    return {};
}

void RefCountLifetimePolicy::collectGarbage(DeletionQueue& deletion_queue,
                                            uint64_t gpu_timeline_value) {
    deletion_queue.process(gpu_timeline_value);
}

}  // namespace

std::unique_ptr<LifetimePolicy> createAutoLifetimePolicy() {
    return std::make_unique<AutoLifetimePolicy>();
}

std::unique_ptr<LifetimePolicy> createManualLifetimePolicy() {
    return std::make_unique<ManualLifetimePolicy>();
}

std::unique_ptr<LifetimePolicy> createRefCountLifetimePolicy() {
    return std::make_unique<RefCountLifetimePolicy>();
}

}  // namespace loom
