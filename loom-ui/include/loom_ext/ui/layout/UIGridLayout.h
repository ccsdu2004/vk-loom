#include <loom_ext/ui/UIExport.h>
#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/layout/UILayout.h>

#include <memory>

namespace loom::ui
{

/// Grid layout with fixed rows and columns. Children outside capacity are hidden.
/// left-to-right, top-to-bottom. Each child is sized to fill its cell.
class LOOM_UI_API UIGridLayout : public UILayout
{
public:
    /// Per-child layout info: grid position and span.
    struct Info : LayoutInfo
    {
        int row = -1;   ///< Grid row (-1 = auto-arrange).
        int col = -1;   ///< Grid column (-1 = auto-arrange).

        Info() = default;
        Info(int r, int c) : row(r), col(c) {}

        std::unique_ptr<LayoutInfo> clone() const override
        {
            return std::make_unique<Info>(*this);
        }
    };

    explicit UIGridLayout(int rows, int columns, float spacing = sizes::kLayoutSpacing);
    ~UIGridLayout() override;

    LOOM_UI_NONCOPYABLE(UIGridLayout);

    /// Add a child with optional grid position info. Without @p info the
    /// child is auto-arranged (UILayout overload). A plain single-argument
    /// call resolves to UILayout::addWidget via the using declaration below.
    UIWidget& addWidget(std::shared_ptr<UIWidget> child, Info info);

    using UILayout::addWidget;

    void setColumns(int columns);
    int columns() const noexcept;

protected:
    void onWidgetAdded(UIWidget& child) override;
    void onWidgetRemoved(UIWidget& child) override;
    void onChildResized() override;

private:
    void doRelayout() override;
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
