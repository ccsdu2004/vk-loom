#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/Predef.h>
#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/widgets/UIWidget.h>
#include <loom_ext/ui/widgets/UIToast.h>

namespace loom::ui {
class UiResourceRegistry;
class UiText;
}


#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::ui
{

class LOOM_UI_API UIManager
{
public:
    UIManager();
    ~UIManager();

    /// Override style for a specific widget type.
    void setWidgetStyle(WidgetType type, std::unique_ptr<UIWidgetStyle> style);
    const UIWidgetStyle* widgetStyle(WidgetType type) const;

    /// Add a pre-built widget tree as a root.
    /// Style and font are injected recursively into the entire subtree.
    void addWidget(std::shared_ptr<UIWidget> widget);

    void removeWidget(UIWidget& widget);
    void clear();

    /// Recursively inject per-type styles into a widget subtree.
    /// Needed when widgets are added outside addWidget() (e.g. UIPanel::setContent).
    void applyWidgetStyle(UIWidget& widget) const;

    void update(float dt);
    bool processEvent(const Event& event);
    void draw(RenderTarget& target, RenderStates states = RenderStates::Default) const;

    /// Optional resource table used by widgets that resolve theme keys
    /// (UIPicture, later UILabel). The manager does not own it.
    void setResourceRegistry(UiResourceRegistry* registry) noexcept;
    UiResourceRegistry* resourceRegistry() const noexcept;

    /// Optional glyph renderer used by UILabel. The manager does not own it.
    void setTextRenderer(UiText* text) noexcept;
    UiText* textRenderer() const noexcept;

    /// Re-resolve docked root positions with the cached parent size.
    /// applyLayout() normally only runs on the first draw / window
    /// resize; call this after a widget's size or visibility changed at
    /// runtime (e.g. an auto-fit panel shown via setVisible) so docked
    /// panels land in their final position immediately.
    void refreshLayout() const;

    /// Size of the area the UI is laid out against (last drawn target
    /// size); zero before the first draw. Popup layers (e.g. the combo
    /// dropdown backdrop) size themselves from this instead of reaching
    /// into Application for the OS window.
    Vec2 uiSize() const noexcept;

    UIWidget* widgetAt(Vec2 point);
    const UIWidget* widgetAt(Vec2 point) const;

    // -- Toasts --------------------------------------------------
    /// Show a transient toast notification (top-centre by default).
    /// Fully transparent to input; stacks up to the style's maxStack
    /// (oldest dropped on overflow). Toasts are removed automatically
    /// once their exit animation completes.
    void showToast(const String& text, const ToastOptions& opts = {});

    /// Number of live toasts (including exit animations).
    std::size_t toastCount() const noexcept;

    // -- Keyboard focus ------------------------------------------
    /// Assign keyboard focus to a widget (nullptr clears). Emits
    /// handleFocusLost() on the previous holder and handleFocusGained()
    /// on the new one.
    void setFocus(UIWidget* widget);
    /// The widget that currently holds keyboard focus, or nullptr.
    UIWidget* focusedWidget() const noexcept;

    using FocusChangedCallback = std::function<void(UIWidget*)>;
    /// Called synchronously whenever focus changes; argument is the new
    /// focused widget or nullptr. Wire this to
    /// InputManager::setKeyboardCapture to suppress game hotkeys.
    void setFocusChangedCallback(FocusChangedCallback cb);

    // -- Popup / active widget ------------------------------------
    /// Register a top-level popup (e.g. a combo dropdown). Takes
    /// ownership: added as a root with maximum z-order; a mouse press
    /// outside it auto-closes it. Replacing an existing popup closes
    /// the previous one first.
    void setPopup(std::shared_ptr<UIWidget> popup);
    /// Close and remove the current popup, if any.
    void closePopup();
    /// The widget currently registered as the popup, or nullptr.
    UIWidget* popupWidget() const noexcept;

    /// Track the widget engaged in the current interaction (e.g. the
    /// combo that opened its popup). Kept weakly: the manager does not
    /// own it, it only observes. Cleared when the popup closes.
    void setActiveWidget(std::shared_ptr<UIWidget> widget) const;
    /// The widget currently active, or nullptr.
    UIWidget* activeWidget() const noexcept;

private:
    void applyLayout(Vec2 parentSize) const;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
