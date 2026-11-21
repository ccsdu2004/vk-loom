#pragma once

#include <loom/FrameContext.h>
#include <loom/Renderer.h>
#include <loom/Window.h>

namespace loom::samples {

// Runs the common sample frame loop: poll events, beginFrame, invoke the
// callback, then endFrame. The callback returns false to abort with exit code 1
// (for example after a per-frame setUniform failure).
template <typename FrameCallback>
int runFrameLoop(Window& window, Renderer& renderer, int max_frames,
                 FrameCallback&& on_frame) {
    int rendered = 0;
    while (window.isOpen() && (max_frames == 0 || rendered < max_frames)) {
        window.pollEvents();
        const FrameContext context = renderer.beginFrame();
        if (!context) {
            continue;
        }
        if (!on_frame(context)) {
            return 1;
        }
        renderer.endFrame();
        ++rendered;
    }
    return 0;
}

}  // namespace loom::samples
