#pragma once

#include <loom/Export.h>

#include <loom/policy/AllocatorPolicy.h>
#include <loom/policy/BackendPolicy.h>
#include <loom/policy/CommandPoolPolicy.h>
#include <loom/policy/CullPolicy.h>
#include <loom/policy/LifetimePolicy.h>
#include <loom/policy/PresentPolicy.h>
#include <loom/policy/SubmitPolicy.h>
#include <loom/policy/SyncPolicy.h>

#include <memory>

namespace loom {

struct LOOM_API Profile {
    std::unique_ptr<SyncPolicy>        sync;
    std::unique_ptr<LifetimePolicy>    lifetime;
    std::unique_ptr<SubmitPolicy>      submit;
    std::unique_ptr<BackendPolicy>     backend;
    std::unique_ptr<AllocatorPolicy>   allocator;
    std::unique_ptr<CullPolicy>        cull;
    std::unique_ptr<CommandPoolPolicy> command_pool;
    std::unique_ptr<PresentPolicy>     present;

    static Profile Simple();
    static Profile Compatible();
    static Profile LargeScene();
    // Returns a completely empty Profile; the caller must fill every policy
    // slot before passing it to Renderer::create().
    static Profile Expert();
};

}  // namespace loom
