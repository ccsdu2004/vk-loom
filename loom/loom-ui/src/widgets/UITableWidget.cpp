#include <loom_ext/ui/widgets/UITableWidget.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/style/UISizes.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/layout/UIVBox.h>
#include <loom_ext/ui/widgets/SizePolicy.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIScrollBar.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UITableWidget::Impl {
    int columns = 0;
    std::vector<float> column_widths;
    std::vector<HAnchor> column_alignments;
    std::vector<String> headers;
    std::vector<std::vector<String>> rows;
    RowFactory row_factory;
    std::shared_ptr<UIWidget> spacer;
    std::shared_ptr<UIVBox> custom_box;
    bool dirty = true;
    int selected = -1;
    bool alternate = true;
    bool row_lines = true;
    bool column_lines = false;
    bool outer_border = true;
    Signal<int> row_selected;
    float row_height = 24.0f;
    float header_height = 26.0f;
    unsigned font_size = 13;
};

UITableWidget::UITableWidget() : UITableWidget(std::string{}) {}

UITableWidget::UITableWidget(const std::string&) : UIScrollableContainer(WidgetType::Table),
                                                   impl_(std::make_unique<Impl>()) {
    setSize({420.0f, 240.0f});
    setScrollStep(20.0f);
    impl_->spacer = std::make_shared<UIWidget>();
    impl_->spacer->setDrawBackground(false);
    setContent(impl_->spacer);
}

UITableWidget::~UITableWidget() = default;

void UITableWidget::setColumnCount(int count) {
    impl_->columns = std::max(0, count);
    impl_->column_widths.resize(static_cast<std::size_t>(impl_->columns),
                                100.0f);
    impl_->column_alignments.resize(
        static_cast<std::size_t>(impl_->columns), HAnchor::Left);
    impl_->dirty = true;
}

void UITableWidget::setColumnWidth(int column, float width) {
    if (column >= 0 && column < impl_->columns) {
        impl_->column_widths[static_cast<std::size_t>(column)] =
            std::max(1.0f, width);
    }
}

void UITableWidget::setColumnAlignment(int column, HAnchor align) {
    if (column >= 0 && column < impl_->columns) {
        impl_->column_alignments[static_cast<std::size_t>(column)] = align;
    }
}

int UITableWidget::columnCount() const noexcept { return impl_->columns; }

void UITableWidget::setHeader(const std::vector<String>& headers) {
    impl_->headers = headers;
    impl_->dirty = true;
}

void UITableWidget::addRow(const std::vector<String>& cells) {
    impl_->rows.push_back(cells);
    impl_->dirty = true;
}

void UITableWidget::setCellText(int row, int column, const String& text) {
    if (row < 0 || row >= static_cast<int>(impl_->rows.size()) || column < 0 ||
        column >= impl_->columns) {
        return;
    }
    impl_->rows[static_cast<std::size_t>(row)]
               [static_cast<std::size_t>(column)] = text;
    impl_->dirty = true;
}

void UITableWidget::clearRows() {
    impl_->rows.clear();
    impl_->selected = -1;
    impl_->dirty = true;
}

int UITableWidget::rowCount() const noexcept {
    return static_cast<int>(impl_->rows.size());
}

void UITableWidget::setRowFactory(RowFactory factory) {
    impl_->row_factory = std::move(factory);
    impl_->dirty = true;
}

void UITableWidget::setScrollOffset(float offset) {
    UIScrollableContainer::setScrollOffset(offset);
}

float UITableWidget::scrollOffset() const noexcept {
    return UIScrollableContainer::scrollOffset();
}

void UITableWidget::setScrollStep(float step) {
    UIScrollableContainer::setScrollStep(step);
}

void UITableWidget::setAlternatingRows(bool value) noexcept {
    impl_->alternate = value;
}
bool UITableWidget::alternatingRows() const noexcept {
    return impl_->alternate;
}
void UITableWidget::setShowRowLines(bool value) noexcept {
    impl_->row_lines = value;
}
bool UITableWidget::showRowLines() const noexcept { return impl_->row_lines; }
void UITableWidget::setShowColumnLines(bool value) noexcept {
    impl_->column_lines = value;
}
bool UITableWidget::showColumnLines() const noexcept {
    return impl_->column_lines;
}
void UITableWidget::setShowOuterBorder(bool value) noexcept {
    impl_->outer_border = value;
}
bool UITableWidget::showOuterBorder() const noexcept {
    return impl_->outer_border;
}

void UITableWidget::setSelectedRow(int row) {
    if (row < -1 || row >= static_cast<int>(impl_->rows.size())) {
        return;
    }
    impl_->selected = row;
}

int UITableWidget::selectedRow() const noexcept { return impl_->selected; }

Signal<int>& UITableWidget::onRowSelected() noexcept {
    return impl_->row_selected;
}

void UITableWidget::rebuildContent() {
    if (impl_->row_factory) {
        if (!impl_->custom_box) {
            impl_->custom_box = std::make_shared<UIVBox>(0.0f);
            impl_->custom_box->setPadding({0.0f, 0.0f});
            impl_->custom_box->setDrawBackground(false);
        }
        while (!impl_->custom_box->children().empty()) {
            impl_->custom_box->removeChild(*impl_->custom_box->children().back());
        }
        for (std::size_t i = 0; i < impl_->rows.size(); ++i) {
            auto row = impl_->row_factory(i);
            if (!row) {
                continue;
            }
            row->setSizePolicy(SizePolicy{SizeMode::Percent, SizeMode::Fixed,
                                          100.0f, impl_->row_height});
            impl_->custom_box->addWidget(std::move(row));
        }
        if (auto* ui_manager = manager()) {
            ui_manager->applyWidgetStyle(*impl_->custom_box);
        }
        if (content() != impl_->custom_box.get()) {
            setContent(impl_->custom_box);
        }
        impl_->custom_box->relayout();
    } else {
        if (!impl_->spacer) {
            return;
        }
        if (content() != impl_->spacer.get()) {
            setContent(impl_->spacer);
        }
        impl_->spacer->setSize(
            {std::max(1.0f, size().x - 12.0f),
             std::max(1.0f, static_cast<float>(impl_->rows.size()) *
                                impl_->row_height)});
    }
    impl_->dirty = false;
    doRelayout();
}

void UITableWidget::doRelayout() {
    UIScrollableContainer::doRelayout();
    if (auto* bar = scrollBar()) {
        const float view_height =
            std::max(0.0f, size().y - impl_->header_height);
        bar->setPosition({size().x - 12.0f, impl_->header_height});
        bar->setSize({12.0f, view_height});
        bar->setScrollArea(static_cast<float>(impl_->rows.size()) *
                               impl_->row_height,
                           view_height);
        bar->setValue(scrollOffset());
    }
}

void UITableWidget::update(float dt) {
    if (impl_->dirty) {
        rebuildContent();
    }
    UIScrollableContainer::update(dt);
}

bool UITableWidget::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    if (const auto* wheel = event.getIf<Event::MouseWheelScrolled>()) {
        const Vec2 point{static_cast<float>(wheel->position.x),
                         static_cast<float>(wheel->position.y)};
        if (contains(point)) {
            setScrollOffset(scrollOffset() - wheel->delta * scrollStep());
            return true;
        }
    }
    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        const Rect bounds{position(), size()};
        if (!bounds.contains(point) ||
            point.y < bounds.position.y + impl_->header_height) {
            return false;
        }
        const float local_y = point.y - bounds.position.y -
                              impl_->header_height + scrollOffset();
        const int row = static_cast<int>(local_y / impl_->row_height);
        if (row >= 0 && row < static_cast<int>(impl_->rows.size())) {
            impl_->selected = row;
            impl_->row_selected.emit(row);
            return true;
        }
    }
    return UIScrollableContainer::processEvent(event);
}

Vec2 UITableWidget::naturalSize() const { return {420.0f, 240.0f}; }

void UITableWidget::draw(RenderTarget& target, RenderStates states) const {
    if (!isVisible()) {
        return;
    }
    const Rect bounds{position(), size()};
    const Rect body{{bounds.position.x, bounds.position.y + impl_->header_height},
                    {bounds.size.x, bounds.size.y - impl_->header_height}};

    const UIWidgetStyle* widget_style = effectiveStyle();
    const bool textured_body =
        widget_style != nullptr && widget_style->normal.isTexture();
    if (textured_body) {
        widget_style->normal.draw(target, body, states);
    } else {
        target.fillRect(body, Color{32, 34, 42, 255});
    }
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;

    const auto draw_cells = [&](const std::vector<String>& cells, float y,
                                Color color, bool selected) {
        if (selected) {
            const Rect row{{bounds.position.x, y},
                           {bounds.size.x - sizes::kScrollbarWidth,
                            impl_->row_height}};
            if (widget_style != nullptr &&
                widget_style->pressed.isTexture()) {
                widget_style->pressed.draw(target, row, states);
            } else {
                target.fillRect(row, Color{60, 90, 150, 220});
            }
        }
        if (text == nullptr || !text->valid()) {
            return;
        }
        TextRunStyle style;
        style.size = static_cast<int>(impl_->font_size);
        style.color = color;
        float x = bounds.position.x + 6.0f;
        for (int col = 0; col < impl_->columns; ++col) {
            const float width = impl_->column_widths[static_cast<std::size_t>(col)];
            const String value = col < static_cast<int>(cells.size())
                                     ? cells[static_cast<std::size_t>(col)]
                                     : String{};
            if (!value.empty()) {
                const TextMetrics metrics = text->measure(value, style);
                float tx = x;
                if (impl_->column_alignments[static_cast<std::size_t>(col)] ==
                    HAnchor::HCenter) {
                    tx += (width - metrics.width) * 0.5f;
                } else if (impl_->column_alignments[static_cast<std::size_t>(
                               col)] == HAnchor::Right) {
                    tx += width - metrics.width;
                }
                TextDrawCommand command;
                command.text = value;
                command.rect = {{std::floor(tx),
                                 y + (impl_->row_height - metrics.height) * 0.5f},
                                {metrics.width, metrics.height}};
                command.style = style;
                text->draw(target, command);
            }
            x += width;
            if (impl_->column_lines) {
                target.fillRect({{x, y}, {1.0f, impl_->row_height}},
                                Color{70, 70, 80, 150});
            }
        }
    };

    if (!impl_->headers.empty()) {
        const Rect header{{bounds.position.x, bounds.position.y},
                          {bounds.size.x, impl_->header_height}};
        if (widget_style != nullptr && widget_style->hover.isTexture()) {
            widget_style->hover.draw(target, header, states);
        } else {
            target.fillRect(header, Color{48, 52, 64, 255});
        }
        draw_cells(impl_->headers, bounds.position.y,
                   (widget_style != nullptr &&
                    widget_style->hover.isTexture())
                       ? Color{26, 36, 56, 255}
                       : Color{220, 220, 230, 255},
                   false);
    }

    target.pushClip(body);
    if (impl_->row_factory && impl_->custom_box) {
        impl_->custom_box->draw(target, states);
    } else {
        const float total =
            static_cast<float>(impl_->rows.size()) * impl_->row_height;
        const float offset = std::clamp(
            scrollOffset(), 0.0f,
            std::max(0.0f, total - body.size.y));
        for (std::size_t i = 0; i < impl_->rows.size(); ++i) {
            const float y = body.position.y +
                            static_cast<float>(i) * impl_->row_height - offset;
            if (y + impl_->row_height < body.position.y ||
                y > body.bottom()) {
                continue;
            }
            if (!textured_body && impl_->alternate && (i % 2u) == 1u &&
                static_cast<int>(i) != impl_->selected) {
                target.fillRect({{bounds.position.x, y},
                                 {bounds.size.x - sizes::kScrollbarWidth,
                                  impl_->row_height}},
                                Color{42, 44, 54, 255});
            }
            draw_cells(impl_->rows[i], y,
                       textured_body ? Color{26, 36, 56, 255}
                                     : Color{210, 214, 222, 255},
                       static_cast<int>(i) == impl_->selected);
            if (impl_->row_lines) {
                target.fillRect(
                    {{bounds.position.x, y + impl_->row_height - 1.0f},
                     {bounds.size.x - sizes::kScrollbarWidth, 1.0f}},
                    Color{70, 70, 80, 150});
            }
        }
    }
    target.popClip();

    if (impl_->outer_border) {
        target.fillRect({{bounds.position.x, bounds.position.y},
                         {bounds.size.x, 1.0f}},
                        Color{100, 100, 120, 200});
        target.fillRect({{bounds.position.x, bounds.bottom() - 1.0f},
                         {bounds.size.x, 1.0f}},
                        Color{100, 100, 120, 200});
    }
    if (auto* bar = scrollBar()) {
        bar->draw(target, states);
    }
}

}  // namespace loom::ui
