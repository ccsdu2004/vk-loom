#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/style/WidgetOutline.h>

#include <optional>

namespace loom::ui
{

/// Per-state visual properties for a single widget interaction state.
///
/// Used by UITableStyle (header, oddRow, evenRow) and any other style
/// that needs a bundle of fill + outline + text colors per visual region.
struct WidgetStateStyle
{
    /// Region fill -- solid colour or texture (atlas-compatible key);
    /// apply() sets the shape state. Textures fall back to the colour.
    Background fillColor{colors::kFillMuted};
    Color textColor = colors::kText;
    WidgetOutline outline;
};

} // namespace loom::ui
