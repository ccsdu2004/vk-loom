#include "PolicyServiceHost.h"

#include <loom/Profile.h>

namespace loom::detail {

void attachPolicyServices(Profile& profile, const PolicyServices& services) {
    attachPolicyServices(profile.sync, services);
    attachPolicyServices(profile.command_pool, services);
    attachPolicyServices(profile.allocator, services);
    attachPolicyServices(profile.cull, services);
}

void detachPolicyServices(Profile& profile) noexcept {
    // Allocator policies stay attached while retired allocations may still be
    // freed through them; only detach services that own transient references.
    detachPolicyServices(profile.sync);
    detachPolicyServices(profile.command_pool);
    detachPolicyServices(profile.cull);
}

}  // namespace loom::detail
