#pragma once

#include <loom/Export.h>

// Deprecated compatibility header. Geometry primitives now live in the
// loom-geometry helper library; new code should include
// <loom_ext/geometry/Primitives.h> and use namespace loom::geometry.
#include <loom_ext/geometry/Primitives.h>

namespace loom::builtin::meshes {
using namespace loom::geometry;
}  // namespace loom::builtin::meshes
