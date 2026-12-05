#pragma once

// Umbrella header for the optional prototype convenience layer. It wraps the
// explicit Loom API without replacing it: every type here ultimately produces
// ordinary MaterialOwner / MeshOwner / TextureOwner handles.
#include <loom_ext/prototype/PrototypeHotReload.h>
#include <loom_ext/prototype/PrototypePipelineBuilder.h>
#include <loom_ext/prototype/PrototypeScene.h>
