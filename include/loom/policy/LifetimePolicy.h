#pragma once

#include <loom/DeletionQueue.h>
#include <loom/Error.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

namespace loom {

using LifetimeToken = uint64_t;

inline constexpr LifetimeToken kInvalidLifetimeToken = 0;

class LifetimePolicy {
public:
    virtual ~LifetimePolicy() = default;

    virtual const char* name() const noexcept = 0;

    // True when the policy manages retire points automatically.
    virtual bool isAutomatic() const noexcept { return false; }

    // Returns a token that stays valid until retire().
    virtual Expected<LifetimeToken, Error> acquire() = 0;

    // Stops framework use of the token and schedules its deleter.
    virtual Expected<void, Error> retire(LifetimeToken token,
                                         DeletionQueue& deletion_queue,
                                         std::function<void()> deleter) = 0;

    // Adds a reference to an existing token (ref-count policies only).
    virtual Expected<void, Error> retain(LifetimeToken token) {
        (void)token;
        return Error{Error::Code::NotImplemented,
                     "LifetimePolicy::retain is not supported by this policy"};
    }

    // Drops one reference; the deleter runs when the last reference is
    // released. Policies without reference counting forward to retire().
    virtual Expected<void, Error> release(LifetimeToken token,
                                          DeletionQueue& deletion_queue,
                                          std::function<void()> deleter) {
        return retire(token, deletion_queue, std::move(deleter));
    }

    // Destroys only resources whose retire value has been reached.
    virtual void collectGarbage(DeletionQueue& deletion_queue,
                                uint64_t gpu_timeline_value) = 0;
};

// Dependency analysis is the framework's job; retire() is called when the
// resource's last known use has been submitted.
std::unique_ptr<LifetimePolicy> createAutoLifetimePolicy();

// The caller chooses the retire point explicitly.
std::unique_ptr<LifetimePolicy> createManualLifetimePolicy();

// Reference-counted policy: acquire() creates a token with count 1; retain()
// and release() adjust the count; the deleter is queued on the last release.
std::unique_ptr<LifetimePolicy> createRefCountLifetimePolicy();

}  // namespace loom
