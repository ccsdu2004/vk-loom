#include <loom_ext/ui/layout/UIGridLayout.h>

#include <numeric>

namespace loom::ui
{

struct UIGridLayout::Impl
{
    int rows_ = 0;
    int columns_ = 2;
};

UIGridLayout::UIGridLayout(int rows, int columns, float spacing)
    : UILayout(WidgetType::Box, spacing), impl_(std::make_unique<Impl>())
{
    impl_->rows_ = std::max(0, rows);
    impl_->columns_ = std::max(1, columns);
}

UIGridLayout::~UIGridLayout() = default;

void UIGridLayout::setColumns(int columns)
{
    impl_->columns_ = std::max(1, columns);
    requestRelayout();
}

int UIGridLayout::columns() const noexcept
{
    return impl_->columns_;
}

UIWidget& UIGridLayout::addWidget(std::shared_ptr<UIWidget> child, Info info)
{
    // Capacity check: add even if full; relayout() ignores overflow children.
    return UILayout::addWidget(std::move(child), &info);
}

void UIGridLayout::onWidgetAdded(UIWidget& /*child*/)
{
    requestRelayout();
}

void UIGridLayout::onWidgetRemoved(UIWidget& /*child*/)
{
    requestRelayout();
}

void UIGridLayout::onChildResized()
{
    requestRelayout();
}

void UIGridLayout::doRelayout()
{
    auto childMargin = [this](UIWidget* w) -> Vec2
    {
        auto* li = layoutInfo(w);
        return li ? li->margin : Vec2{0.f, 0.f};
    };

    auto& kids = children();
    int n = static_cast<int>(kids.size());
    if (n == 0 || impl_->columns_ <= 0)
        return;

    int cols = impl_->columns_;
    int maxCells = (impl_->rows_ > 0) ? impl_->rows_ * cols : n;
    int rows = (impl_->rows_ > 0) ? impl_->rows_ : (n + cols - 1) / cols;
    int used = std::min(n, maxCells);

    // -- Phase 1: determine child grid positions ------------
    struct CellPos { int row, col; };
    std::vector<CellPos> positions(used);
    int autoIdx = 0;
    for (int i = 0; i < used; ++i)
    {
        auto* li = layoutInfo(kids[i]);
        auto* info = li ? static_cast<const Info*>(li) : nullptr;
        if (info && info->row >= 0 && info->col >= 0)
        {
            positions[i] = {info->row, info->col};
        }
        else
        {
            positions[i] = {autoIdx / cols, autoIdx % cols};
            ++autoIdx;
        }
    }

    auto sz = size();
    bool autoSized = (sz.x <= 0.f || sz.y <= 0.f);

    // -- Phase 2: compute cell sizes ------------------------
    if (autoSized)
    {
        // Per-row content heights + uniform column content width,
        // plus per-row / uniform margin maxima.
        std::vector<float> rowContentH(rows, 0.f);
        std::vector<float> rowMarginV(rows, 0.f);
        float maxContentW = 0.f;
        float maxMarginH   = 0.f;

        for (int i = 0; i < used; ++i)
        {
            auto* child = kids[i];
            auto s = child->hasFixedSize()
                ? child->size()
                : child->naturalSize();
            auto mg = childMargin(child);
            maxContentW = std::max(maxContentW, s.x);
            maxMarginH  = std::max(maxMarginH,  mg.x);
            int r = positions[i].row;
            rowContentH[r] = std::max(rowContentH[r], s.y);
            rowMarginV[r]  = std::max(rowMarginV[r],  mg.y);
        }

        // Column pitch = content + both margins + spacing
        float colStep = maxContentW + maxMarginH * 2.f + spacing();

        // Row origins (top of each row, before per-child margin)
        std::vector<float> rowY(rows, padding().y);
        for (int r = 1; r < rows; ++r)
            rowY[r] = rowY[r - 1] + rowContentH[r - 1]
                    + rowMarginV[r - 1] * 2.f + spacing();

        for (int i = 0; i < used; ++i)
        {
            auto* child = kids[i];
            int row = positions[i].row;
            int col = positions[i].col;
            auto mg = childMargin(child);

            float x = padding().x + col * colStep + mg.x;
            float y = rowY[row] + mg.y;

            child->setPosition({x, y});
            if (!child->hasFixedSize())
                assignPixels(*child, {maxContentW, rowContentH[row]});
        }

        // Auto-size the grid itself
        float totalW = maxContentW * cols + maxMarginH * 2.f * cols
                     + spacing() * (cols - 1) + padding().x * 2.f;
        float totalH = std::accumulate(rowContentH.begin(), rowContentH.end(), 0.f)
                     + std::accumulate(rowMarginV.begin(), rowMarginV.end(), 0.f) * 2.f
                     + spacing() * (rows - 1) + padding().y * 2.f;
        assignPixels(*this, {totalW, totalH});
    }
    else
    {
        // Explicit size -- uniform cells, each child's margin reduces its content area
        float availW = sz.x - padding().x * 2.f;
        float availH = sz.y - padding().y * 2.f;
        if (availW < 0.f) 
            availW = 0.f;
        if (availH < 0.f) 
            availH = 0.f;

        float cellW = (availW - (cols - 1) * spacing()) / cols;
        if (cellW < 0.f) 
            cellW = 0.f;

        float cellH = 0.f;
        if (availH > 0.f && rows > 0)
        {
            cellH = (availH - (rows - 1) * spacing()) / rows;
        }
        else
        {
            for (int i = 0; i < n; ++i)
                cellH = std::max(cellH, kids[i]->naturalSize().y);
        }
        if (cellH < 0.f) 
            cellH = 0.f;

        for (int i = 0; i < used; ++i)
        {
            auto* child = kids[i];
            int row = positions[i].row;
            int col = positions[i].col;
            auto mg = childMargin(child);

            float x = padding().x + col * (cellW + spacing()) + mg.x;
            float y = padding().y + row * (cellH + spacing()) + mg.y;

            child->setPosition({x, y});
            if (!child->hasFixedSize())
                assignPixels(*child, {cellW - mg.x * 2.f, cellH - mg.y * 2.f});
        }
    }
}

} // namespace loom::ui
