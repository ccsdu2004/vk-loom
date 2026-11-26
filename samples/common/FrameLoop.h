#pragma once

#include <loom/FrameContext.h>
#include <loom/Renderer.h>
#include <loom/Window.h>

#include "Screenshot.h"

#include <cstdio>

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
        if (window.keyState(loom::Key::F12).pressed) {
            const std::string path = screenshotPath();
            if (saveScreenshot(window, path)) {
                std::fprintf(stderr, "screenshot: %s\n", path.c_str());
            } else {
                std::fprintf(stderr, "screenshot failed\n");
            }
        }
        ++rendered;
    }
    return 0;
}

}  // namespace loom::samples
