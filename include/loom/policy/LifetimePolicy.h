#pragma once

#include <loom/DeletionQueue.h>
#include <loom/Error.h>

#include <cstdint>
#include <functional>
#include <unordered_set>

namespace loom {

using LifetimeToken = uint64_t;

inline constexpr LifetimeToken kInvalidLifetimeToken = 0;

class LifetimePolicy {
public:
    virtual ~LifetimePolicy() = default;

    virtual const char* name() const noexcept = 0;

    // Returns a token that stays valid until retire().
    virtual Expected<LifetimeToken, Error> acquire() = 0;

    // Stops framework use of the token and schedules its deleter.
    virtual Expected<void, Error> retire(LifetimeToken token,
                                         DeletionQueue& deletion_queue,
                                         std::function<void()> deleter) = 0;

    // Destroys only resources whose retire value has been reached.
    virtual void collectGarbage(DeletionQueue& deletion_queue,
                                uint64_t gpu_timeline_value) = 0;
};

namespace detail {

class LifetimeTokenTracker {
public:
    Expected<LifetimeToken, Error> acquire();
    Expected<void, Error> retire(LifetimeToken token,
                                 std::function<void()> deleter,
                                 DeletionQueue& deletion_queue);
    void collectGarbage(DeletionQueue& deletion_queue,
                        uint64_t gpu_timeline_value);

private:
    LifetimeToken next_token_ = 1;
    std::unordered_set<LifetimeToken> live_tokens_;
};

}  // namespace detail

// Dependency analysis is the framework's job; retire() is called when the
// resource's last known use has been submitted.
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
    detail::LifetimeTokenTracker tracker_;
};

// The caller chooses the retire point explicitly.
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
    detail::LifetimeTokenTracker tracker_;
};

}  // namespace loom
