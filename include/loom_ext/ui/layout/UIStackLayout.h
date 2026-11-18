#include <loom_ext/ui/UIExport.h>
#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/layout/UILayout.h>

#include <memory>
#include <string>

namespace loom::ui
{

/// Layout that shows one child at a time (card-stack pattern).
///
/// Each child is added with a name and displayed exclusively.
/// The active child fills the stack's content area; inactive
/// children are hidden.  Useful for multi-phase screens like
/// battle results, historical comparison, victory text, etc.
class LOOM_UI_API UIStackLayout : public UILayout
{
public:
    UIStackLayout();
    ~UIStackLayout() override;

    LOOM_UI_NONCOPYABLE(UIStackLayout);
    UIStackLayout(UIStackLayout&&) = delete;
    UIStackLayout& operator=(UIStackLayout&&) = delete;

    /// Add a named page.  Ownership is taken; the page is hidden
    /// unless it is the first page added (which becomes active).
    ///
    /// Pages must be added through this method, not the inherited
    /// UILayout::addWidget -- a child added without a name is unreachable
    /// (showPage() resolves pages by name) and stays hidden forever.
    void addPage(const std::string& name, std::shared_ptr<UIWidget> widget);

    /// Reference size for percent/flex pages (usually the window size).
    /// If not set, the stack auto-detects it from the UIManager's
    /// uiSize(), falling back to the parent's content area -- so
    /// percent/flex pages resolve against a real reference without a
    /// manual call. Call this only to pin an explicit reference.
    void setBaseSize(Vec2 size);
    Vec2 baseSize() const noexcept;

    /// Switch to the named page.  No-op if name is not found.
    void showPage(const std::string& name);

    /// Navigate to next/previous page (wraps around).
    void nextPage();
    void prevPage();

    std::size_t pageCount() const noexcept;
    std::size_t currentIndex() const noexcept;
    const std::string& currentName() const;

    // -- Only forward to the current page ---------------------
    Vec2 naturalSize() const override;
    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace loom::ui
