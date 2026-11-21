#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/Predef.h>
#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/layout/UIDock.h>
#include <loom_ext/ui/widgets/UIUnit.h>
#include <loom_ext/ui/widgets/SizePolicy.h>


#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace loom::ui
{

class Background;

enum class WidgetType
{
    Label,
    Button,
    ImageButton,
    ProgressBar,
    Slider,
	ScrollBar,
	Table,
    Panel,
	Line,
	Box,
	MiniMap,
	StatsPanel,
	BattleResult,
	Picture,
	SegmentedControl,
	TilePalette,
	Spacer,
	List,
	TabWidget,
    CheckBox,
    RadioButton,
    LineEdit,
    Toast,
    Tree,
    ComboBox,
    CardItem,
	AttributeChart,
};

/// Base class of every widget. Always construct through
/// std::make_shared -- the tree owners (UIManager roots, layout children)
/// hold shared_ptr, and UIWidgetRef / popup handles rely on the resulting
/// control block (shared_from_this). Never allocate a widget on the stack
/// or with raw new: shared_from_this() would throw std::bad_weak_ptr, and
/// addWidget() transferring ownership would double-free at scope end.
/// Widgets are NOT movable (UI-P2-4): they derive from
/// enable_shared_from_this, and moving one leaves the moved-to object's
/// weak_this unspecified (MSVC copies the source's, so shared_from_this()
/// would hand back the OLD widget; libc++ resets it and throws
/// bad_weak_ptr). Every widget is built with make_shared, so nothing needs
/// to move -- rebuild the subtree instead.
class LOOM_UI_API UIWidget : public std::enable_shared_from_this<UIWidget>
{
public:
    WidgetType widgetType() const noexcept;

    enum class State
    {
        Normal,
        Hover,
        Pressed,
        Disabled
    };

    UIWidget();
    virtual ~UIWidget();

    UIWidget(UIWidget&&) = delete;
    UIWidget& operator=(UIWidget&&) = delete;
    LOOM_UI_NONCOPYABLE(UIWidget);

    // -- Tree hierarchy ------------------------------------------

    /// Whether @p type is an interactive widget that reacts to pointer
    /// hover with visual feedback (color / scale). Non-interactive types
    /// must stay visually inert under the pointer.
    static bool isInteractiveType(WidgetType type);

    /// Parent in the widget tree (nullptr for roots).
    UIWidget* parent() const noexcept;

    // -- Geometry ------------------------------------------------

    /// Set position. If this widget has a parent, it's treated as
    /// an offset from the parent's content area -- the child follows
    /// automatically when the parent moves or resizes.
    /// For root widgets (no parent), it's an absolute screen position.
    void setPosition(Vec2 pos);
    Vec2 position() const noexcept;

    /// Recompute absolute position from parent's current content rect.
    /// Called automatically when parent moves/resizes; call this
    /// manually after changing a parent's position in bulk.
    void syncFromParent();

    // -- Responsive sizing ----------------------------------------

    /// Authoritative pixel sizing: writes UIUnit::px on both axes, so
    /// layout containers read this widget's size instead of assigning it.
    /// Use setWidth/setHeight(UIUnit) for container-driven axes.
    virtual void setSize(Vec2 size);
    Vec2 size() const noexcept;

    /// Same as setSize, but without the early-out: the pixel axis is set
    /// even if the current size already matches, keeping it writable by a
    /// parent layout that assigns each frame. Intended for the HUD
    /// window-aware engine (HudLayoutEngine), which re-sizes window-edge
    /// widgets every resize while those widgets stay docked (layout-owned
    /// position) and flex-sized (layout-owned height).
    void setSizeForced(Vec2 size);

    /// Same as setSize, plus a sticky flag consumed by layouts that key
    /// off hasFixedSize() (UIGridLayout measurement, UIBox self auto-size).
    [[deprecated("Use setSizePolicy(SizePolicy::fixed(w,h)) instead")]]
    void setFixedSize(Vec2 size);
    bool hasFixedSize() const noexcept;

    [[deprecated("Use setSizePolicy() with SizeMode::Fixed/Percent/Flex instead")]]
    void setWidth(const UIUnit& unit);
    [[deprecated("Use setSizePolicy() with SizeMode::Fixed/Percent/Flex instead")]]
    void setHeight(const UIUnit& unit);

    UIUnit widthUnit() const noexcept;
    UIUnit heightUnit() const noexcept;

    // -- SizePolicy (intent-driven sizing) -------------------

    /// Declare sizing intent for both axes at once.  Replaces the
    /// fragmented setSize/setFixedSize/setWidth/setHeight pattern.
    ///   Fixed(w,h)   -> widget-owned pixels, layout reads but never writes
    ///   Flex(w,h)    -> proportional share of remaining space
    ///   Percent(w,h) -> percentage of parent container
    ///   Natural()    -> content-determined (text/image intrinsic size)
    ///   FillParent() -> shorthand for percent(100, 100)
    void setSizePolicy(const SizePolicy& policy);

    /// Current sizing policy (derived from widthUnit/heightUnit +
    /// hasFixedSize flag).
    SizePolicy sizePolicy() const noexcept;

    /// Content-determined natural size (used when unit is Natural).
    /// Override in subclasses that support content sizing (UILabel, etc.).
    virtual Vec2 naturalSize() const;

    /// Natural size when the resolved cross-axis size is known, e.g. the
    /// width a box layout assigned to a text label. Text widgets override
    /// this to wrap their content at @p crossSize and report the real
    /// (multi-line) height; the default just returns naturalSize().
    /// Called by UIBox while resolving Natural main-axis sizes.
    virtual Vec2 naturalSizeForWidth(float crossSize) const;

    /// Called by child widgets when their size changes.
    /// Override in container subclasses (UIBox) to trigger re-layout.
    virtual void onChildResized();

    /// Request parent container to re-layout. Call after content changes
    /// that affect natural size (e.g. text change, image change).
    void requestLayout();
    bool isLayoutDirty() const noexcept;
    void clearLayoutDirty() noexcept;

    virtual void setVisible(bool visible);
    bool isVisible() const noexcept;

    void setEnabled(bool enabled);
    bool isEnabled() const noexcept;

    void setZOrder(int z);
    int zOrder() const noexcept;

    /// Resource key of the label font this widget should render with.
    /// Defaults to the resolved style's fontKey (empty -> the built-in
    /// uwe::render::font::kUI); a theme can retarget it per widget
    /// type via <fontKey>.
    const std::string& fontKey() const noexcept;

    void setDock(UIDock dock);
    const UIDock& dockLayout() const noexcept;

    void setStyle(const UIWidgetStyle* style);
    const UIWidgetStyle* style() const noexcept;

    /// Resolved style: per-widget override if set, otherwise manager default.
    const UIWidgetStyle* effectiveStyle() const noexcept;

    /// The resolved style cast to @p T, or nullptr when it is missing or is
    /// not a @p T (a theme assigned a foreign style, or the family's base
    /// style rather than the requested subclass).
    ///
    /// This must be dynamic_cast. Matching styleType() against T::staticType()
    /// only proves the style *family*, never the concrete class: one
    /// WidgetType is shared by sibling classes, and by classes in other
    /// modules -- UIPanelStyle and ScenarioPanelStyle both report
    /// WidgetType::Panel, UICardItemStyle and its parameterized subclasses
    /// likewise. static_cast across siblings is undefined behaviour: it
    /// silently reads the derived members past the end of the base object
    /// (garbage/NaN geometry) instead of failing. The RTTI walk is paid
    /// only on style injection, never per frame.
    template <typename T>
    const T* styleAs() const noexcept
    {
        return dynamic_cast<const T*>(effectiveStyle());
    }

    /// Set a default style owned by this widget instance.
    /// Used by widget constructors so effectiveStyle() never returns null.
    void setOwnedDefaultStyle(std::unique_ptr<UIWidgetStyle> style);

    /// Stored by UIManager during addWidget() for deferred style injection
    /// (e.g. when UIPanel::setContent() replaces the content subtree).
    void setManager(class UIManager* m);
    UIManager* manager() const noexcept;

    // -- Box model ----------------------------------------------

    /// Padding inside the border-box (before content/children).
    /// x = per-side horizontal, y = per-side vertical (applied to both sides equally).
    virtual void setPadding(Vec2 hv);
    Vec2 padding() const noexcept;

    /// Content-area rect = border-box inset by padding.
    /// { position.x + pad.x, position.y + pad.y, size.x - 2*pad.x, size.y - 2*pad.y }
    Rect contentRect() const noexcept;

    State currentState() const noexcept;

    /// Current animated hover scale (1.0 when not hovering).
    float currentHoverScale() const noexcept;

    /// Transform that scales around the widget centre by currentHoverScale().
    Transform2D getHoverTransform() const;

    // -- State color transition ---------------------------------
    /// Enable/disable the animated fill-color blend on state changes
    /// (hover/pressed). Enabled by default; textured/nine-patch
    /// backgrounds are never blended regardless of this flag.
    void setColorTransition(bool enabled);
    bool colorTransitionEnabled() const noexcept;
    /// Duration of the color blend in seconds (default 0.25).
    void setColorTransitionDuration(float seconds);
    /// Set the base (non-hover) color the widget animates away from on
    /// hover. Used when the themed normal Background is missing or to
    /// override it; default Color::White.
    void setBaseColor(Color color);
    Color baseColor() const noexcept;

    // -- Background fill -----------------------------------------
    /// Enable/disable the solid-background fill in the default draw().
    /// Enabled by default -- useful for debugging widget bounds and
    /// ensuring every widget type renders something visible.
    void setDrawBackground(bool draw);
    bool drawBackground() const noexcept;

    /// Corner radius for the background fill shape (default 0 = square).
    void setCornerRadius(float radius);
    float cornerRadius() const noexcept;

    virtual void update(float dt);
    virtual bool contains(Vec2 point) const;

    /// Hit-test this widget and its subtree: children first (front-most =
    /// highest z-order), then self; returns the deepest matching widget.
    /// Const query -- the returned pointer is non-const for convenience.
    virtual UIWidget* hitTest(Vec2 point) const;

    virtual bool processEvent(const Event& event);

    // -- Keyboard focus (UIManager) ------------------------------
    /// Whether this widget can hold keyboard focus (text input, ...).
    /// Default false. UIManager routes TextEntered/KeyPressed only to
    /// the focused widget.
    virtual bool acceptsFocus() const;
    /// Internal hook -- called by UIManager when this widget gains global
    /// keyboard focus. Subclasses update state here; the "handle" prefix
    /// keeps the name free for a public signal (e.g. onFocusGained()).
    virtual void handleFocusGained();
    /// Internal hook -- called by UIManager when this widget loses focus.
    virtual void handleFocusLost();

    /// Internal hook -- called by the UIManager destructor while every
    /// root is still alive: widgets holding handles into the manager
    /// (a popup/backdrop registered as roots) must drop them now, since
    /// afterwards they could no longer tell a live manager from a dead
    /// one. Overrides must not call back into the manager.
    virtual void handleManagerDestroyed();

    /// Called by UIManager after a theme switch (setWidgetStyle) has
    /// re-injected default styles into the tree.  Override to drop
    /// cached geometry / dirty flags that depend on style values.
    /// The default is a no-op -- most widgets already re-read styles
    /// every frame and need no explicit invalidation.
    virtual void onThemeUpdated() {}

    /// Base implementation draws a filled rectangle (currentFillColor)
    /// when drawBackground() is true.  Subclasses may override to add
    /// their own rendering; call UIWidget::draw() to get the base fill.
    virtual void draw(RenderTarget& target, RenderStates states) const;

protected:
    /// Construct with an explicit widget type -- subclasses that resolve
    /// a non-Label style (UIManager::resolve keys off widgetType()) pass
    /// their type here instead of calling setWidgetType() in the ctor
    /// body (RP-12). The default ctor keeps the Label type so a bare
    /// UIWidget (tests, generic placeholders) still resolves the Label
    /// style.
    explicit UIWidget(WidgetType type);

    void setWidgetType(WidgetType type);

    virtual void onStateChanged(State from, State to);

    /// Fill color for the current interaction state. By value -- the
    /// hover state may return a color blended by the color-transition
    /// tween, which is a temporary (not a persisted style color).
    Color currentFillColor() const noexcept;

    /// Background for the current interaction state (solid colour or texture).
    /// May return nullptr when no style is assigned. The returned pointer is
    /// only stable for texture-style backgrounds; for animated solid-color
    /// hover states callers must use currentFillColor() instead.
    const Background* currentBackground() const noexcept;

    void setState(State state);

    /// True when @p event is a left-button release landing while the
    /// widget is in Hover state -- the standard click gesture (press
    /// started inside, cursor still inside on release). Shared event
    /// decode for click-like widgets (buttons, check/radio boxes); base
    /// processEvent() has already run its press/release state machine by
    /// the time this is meaningful.
    bool releasedInside(const Event& event) const;

    /// Shared click-decode tail for click-like widgets: runs
    /// UIWidget::processEvent() first, then invokes @p onClick when the
    /// event is a releasedInside click. Returns false when the base
    /// rejects the event, true otherwise (the widget consumes its area
    /// whether or not the gesture resolved to a click).
    /// Callers needing extra handling (UITextButton's right-press) run it
    /// after this call.
    template<typename F>
    bool processClickEvent(const Event& event, F&& onClick)
    {
        if (!UIWidget::processEvent(event))
            return false;
        if (releasedInside(event))
            static_cast<F&&>(onClick)();
        return true;
    }

    // -- Responsive sizing units (subclasses may read for layout) ----
    UIUnit widthUnit_{UIUnit::natural()};
    UIUnit heightUnit_{UIUnit::natural()};

private:
    friend class UIManager;
    friend class UILayout;

    // Called by UILayout during adoption/removal
    void setParent(UIWidget* p);

    // Called by UIManager during widget registration
    void setManagerDefaultStyle(const UIWidgetStyle* style);

    /// Layout-engine channel: writes pixels WITHOUT touching the sizing
    /// units. Only UILayout (via assignChildSize) may call this -- a parent
    /// assignment must never turn a child's axis into px-fixed.
    virtual void applyAssignedSize(Vec2 size);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
