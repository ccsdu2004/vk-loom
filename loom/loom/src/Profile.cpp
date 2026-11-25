#include <loom/Profile.h>

namespace loom {

Profile Profile::Simple() {
    Profile profile;
    profile.sync = createTimelineSyncPolicy();
    profile.lifetime = createAutoLifetimePolicy();
    profile.submit = createCpuSortedSubmitPolicy();
    profile.backend = createDynamicRenderingBackend();
    profile.allocator = createVmaAllocatorPolicy();
    profile.cull = createFrustumCullPolicy();
    profile.command_pool = createPerFrameCommandPool();
    profile.present = createVSyncPresentPolicy();
    return profile;
}

Profile Profile::Compatible() {
    Profile profile;
    profile.sync = createFenceArraySyncPolicy();
    profile.lifetime = createManualLifetimePolicy();
    profile.submit = createImmediateSubmitPolicy();
    profile.backend = createLegacyRenderPassBackend();
    profile.allocator = createVmaAllocatorPolicy();
    profile.cull = createFrustumCullPolicy();
    profile.command_pool = createPerFrameCommandPool();
    profile.present = createVSyncPresentPolicy();
    return profile;
}

Profile Profile::LargeScene() {
    Profile profile;
    profile.sync = createTimelineSyncPolicy();
    profile.lifetime = createAutoLifetimePolicy();
    profile.submit = createGpuDrivenSubmitPolicy();
    profile.backend = createDynamicRenderingBackend();
    profile.allocator = createVmaAllocatorPolicy();
    profile.cull = createGpuCullPolicy();
    profile.command_pool = createPerThreadCommandPool();
    profile.present = createMailboxPresentPolicy();
    return profile;
}

Profile Profile::Expert() {
    return Profile{};
}

}  // namespace loom
