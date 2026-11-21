#pragma once

#include <loom_ext/ui/UiEvent.h>
#include <loom_ext/ui/UiPainter.h>
#include <loom_ext/ui/UiTypes.h>

#include <cstdint>

// Keep the ported widget code close to the upstream source: the macro name
// mirrors the original non-copyable helper while living entirely in loom_ui.
#define LOOM_UI_NONCOPYABLE(Type)          \
    Type(const Type&) = delete;            \
    Type& operator=(const Type&) = delete

namespace loom::ui {

class UIWidget;
class UILayout;
class UIBox;
class UIManager;
class UIWidgetStyle;
class UIStyleDefaults;
class UiTheme;
class UIButtonStyle;
class UITextButton;
class UIPanel;
class UIPanelStyle;
class UIPicture;
class UIPictureStyle;
class UILabel;
class UICheckBox;
class UICheckBoxStyle;
class UIComboBox;
class UIContextMenu;
class UIImageButton;
class UILine;
class UILineEdit;
class UILineEditStyle;
class UILineStyle;
class UIProgressBar;
class UIProgressBarStyle;
class UIRadioButton;
class UIRadioButtonStyle;
class UIRadioGroup;
class UIRichLabel;
class UIListWidget;
class UIScrollBar;
class UIScrollBarStyle;
class UIScrollableContainer;
class UISegmentedControl;
class UISlider;
class UITableWidget;
class UITabWidget;
class UITreeWidget;
class UISliderStyle;
class UISpacer;
class Background;
class UiPainter;
class UiRenderTarget;
class UiResourceRegistry;
class UIText;
class UIShapeCache;

struct UIUnit;
struct SizePolicy;
struct UIDock;
struct WidgetOutline;
struct WidgetOutlineStates;
struct WidgetStateStyle;
struct TextMetrics;
struct TextRunStyle;
struct TextDrawCommand;

enum class WidgetType;
enum class SizeMode : std::uint8_t;
enum class HAnchor;
enum class VAnchor;

}  // namespace loom::ui
