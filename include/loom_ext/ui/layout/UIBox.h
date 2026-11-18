#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/layout/UILayout.h>

#include <memory>

namespace loom::ui
{

enum class BoxOrientation : std::uint8_t
{
    Horizontal,
    Vertical
};

/// Per-child layout hint -- overrides the box-wide default alignment.
/// Passed to addWidget(ptr, hint), stored as cloned LayoutInfo in the container.
struct UIBoxLayoutInfo : LayoutInfo
{
    HAnchor hAlign = HAnchor::None;
    VAnchor vAlign = VAnchor::None;

    UIBoxLayoutInfo() = default;
    explicit UIBoxLayoutInfo(HAnchor ha, VAnchor va = VAnchor::None, Vec2 m = {0.f, 0.f})
        : LayoutInfo(m), hAlign(ha), vAlign(va) {}

    std::unique_ptr<LayoutInfo> clone() const override
    {
        return std::make_unique<UIBoxLayoutInfo>(*this);
    }
};

/// Base class for horizontal/vertical box layouts.
/// Children are added via addWidget(unique_ptr<T>) and laid out automatically.
class LOOM_UI_API UIBox : public UILayout
{
public:
    explicit UIBox(BoxOrientation orientation, float spacing = sizes::kLayoutSpacing);
    ~UIBox() override;

    LOOM_UI_NONCOPYABLE(UIBox);
    UIBox(UIBox&&) = delete;
    UIBox& operator=(UIBox&&) = delete;

    /// Recalculate child positions. Called automatically on addWidget().
    void doRelayout() override;

    /// Content-determined size: children along the main axis plus
    /// spacing/margins/padding, widest child across. Matches the auto-size
    /// formula in relayout() so an unsized box reports a useful extent
    /// (the base naturalSize would return the current size, often 0).
    Vec2 naturalSize() const override;

    /// Cross-axis alignment of children (horizontal axis for VBox).
    void setChildAlignment(HAnchor align);
    HAnchor childAlignment() const noexcept;

    /// Cross-axis alignment of children (vertical axis for HBox).
    void setChildVAnchor(VAnchor align);
    VAnchor childVAnchor() const noexcept;

    // -- Per-child alignment ----------------------------------
    /// Add a child with per-widget alignment and margin override.
    /// Overrides the box-wide setChildAlignment / setChildVAnchor for this child.
    UIWidget& addWidget(std::shared_ptr<UIWidget> child, HAnchor ha, VAnchor va = VAnchor::None, Vec2 margin = {0.f, 0.f});

    using UILayout::addWidget;

protected:
    void onWidgetAdded(UIWidget& child) override;
    void onWidgetRemoved(UIWidget& child) override;
    void onChildResized() override;
    void applyAssignedSize(Vec2 size) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
