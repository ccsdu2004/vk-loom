#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom/Window.h>

#include <vector>

namespace loom::ui {

/// Converts the Window's per-poll mouse snapshot into UI events. Call after
/// Window::pollEvents() and feed the result to UIManager::processEvent().
LOOM_UI_API std::vector<Event> pollWindowEvents(const loom::Window& window);

}  // namespace loom::ui
