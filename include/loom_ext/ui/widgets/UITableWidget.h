#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIScrollableContainer.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::ui {

/// Lightweight table: fixed columns, optional pinned header, string cells,
/// zebra/row/column lines, single-row selection and an internal scroll bar.
class LOOM_UI_API UITableWidget : public UIScrollableContainer {
public:
    using RowFactory = std::function<std::shared_ptr<UIWidget>(std::size_t row)>;

    UITableWidget();
    explicit UITableWidget(const std::string& name);
    ~UITableWidget() override;

    void setColumnCount(int count);
    void setColumnWidth(int column, float width);
    void setColumnAlignment(int column, HAnchor align);
    int columnCount() const noexcept;

    void setHeader(const std::vector<String>& headers);
    void addRow(const std::vector<String>& cells);
    void setCellText(int row, int column, const String& text);
    void clearRows();
    int rowCount() const noexcept;

    void setRowFactory(RowFactory factory);

    void setScrollOffset(float offset);
    float scrollOffset() const noexcept;
    void setScrollStep(float step);

    void setAlternatingRows(bool value) noexcept;
    bool alternatingRows() const noexcept;
    void setShowRowLines(bool value) noexcept;
    bool showRowLines() const noexcept;
    void setShowColumnLines(bool value) noexcept;
    bool showColumnLines() const noexcept;
    void setShowOuterBorder(bool value) noexcept;
    bool showOuterBorder() const noexcept;

    void setSelectedRow(int row);
    int selectedRow() const noexcept;
    Signal<int>& onRowSelected() noexcept;

    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

protected:
    void doRelayout() override;

private:
    void rebuildContent();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
