#include <loom/policy/LifetimePolicy.h>

#include <memory>
#include <unordered_set>
#include <utility>

namespace loom {
namespace {

class LifetimeTokenTracker {
public:
    Expected<LifetimeToken, Error> acquire() {
        LifetimeToken token = next_token_++;
        live_tokens_.insert(token);
        return token;
    }

    Expected<void, Error> retire(LifetimeToken token,
                                 std::function<void()> deleter,
                                 DeletionQueue& deletion_queue) {
        auto it = live_tokens_.find(token);
        if (it == live_tokens_.end()) {
            return Error{Error::Code::InvalidLifetimeToken,
                         "LifetimePolicy::retire: unknown or already retired "
                         "token"};
        }

        live_tokens_.erase(it);
        if (deleter) {
            deletion_queue.push(std::move(deleter));
        }
        return {};
    }

    void collectGarbage(DeletionQueue& deletion_queue,
                        uint64_t gpu_timeline_value) {
        deletion_queue.process(gpu_timeline_value);
    }

private:
    LifetimeToken next_token_ = 1;
    std::unordered_set<LifetimeToken> live_tokens_;
};

class AutoLifetimePolicy final : public LifetimePolicy {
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

}  // namespace

std::unique_ptr<LifetimePolicy> createAutoLifetimePolicy() {
    return std::make_unique<AutoLifetimePolicy>();
}

std::unique_ptr<LifetimePolicy> createManualLifetimePolicy() {
    return std::make_unique<ManualLifetimePolicy>();
}

}  // namespace loom
