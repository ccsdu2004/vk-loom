#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom/Window.h>

#include <vector>

namespace loom::ui {

/// Maps a window/screen-space point to framebuffer pixels using the actual
/// window and framebuffer sizes. Prefer this over contentScale: Windows may
/// report a content scale that differs from framebuffer / window size.
LOOM_UI_API Vec2i mapWindowPointToFramebuffer(Vec2 point, Vec2 window_size,
                                             Vec2 framebuffer_size) noexcept;

/// Converts the Window's per-poll mouse snapshot into UI events. Call after
/// Window::pollEvents() and feed the result to UIManager::processEvent().
LOOM_UI_API std::vector<Event> pollWindowEvents(const loom::Window& window);

}  // namespace loom::ui
