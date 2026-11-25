#pragma once

namespace loom::ui::font {

/// Default font key used when a style leaves `fontKey` empty. The UI
/// resource registry decides which concrete FontAtlas this resolves to.
inline constexpr const char* kUI = "ui/default";

}  // namespace loom::ui::font
