#pragma once

namespace loom {
class Renderer;
}

namespace loom::detail {

// Test/diagnostic hook: blocks until the renderer's device is idle.
void rendererWaitIdle(Renderer& renderer);

}  // namespace loom::detail
