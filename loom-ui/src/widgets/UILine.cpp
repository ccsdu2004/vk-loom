#include <loom_ext/ui/widgets/UILine.h>

#include <loom_ext/ui/style/UILineStyle.h>

#include <algorithm>
#include <memory>
#include <optional>

namespace loom::ui {

struct UILine::Impl {
    Orientation orientation = Horizontal;
    std::optional<Color> color;
    std::optional<float> thickness;
    std::optional<float> ratio;
    UILineStyle fallback;
};

UILine::UILine() : UIWidget(WidgetType::Line), impl_(std::make_unique<Impl>()) {
    setSize({200.0f, 1.0f});
}

UILine::~UILine() = default;

void UILine::setOrientation(Orientation orientation) {
    impl_->orientation = orientation;
}

UILine::Orientation UILine::orientation() const noexcept {
    return impl_->orientation;
}

void UILine::setLineColor(Color color) { impl_->color = color; }
Color UILine::lineColor() const noexcept {
    if (impl_->color) {
        return *impl_->color;
    }
    if (const auto* style = styleAs<UILineStyle>()) {
        return style->lineColor;
    }
    return impl_->fallback.lineColor;
}
void UILine::setLineThickness(float thickness) {
    impl_->thickness = thickness;
}
float UILine::lineThickness() const noexcept {
    if (impl_->thickness) {
        return *impl_->thickness;
    }
    if (const auto* style = styleAs<UILineStyle>()) {
        return style->lineThickness;
    }
    return impl_->fallback.lineThickness;
}
void UILine::setLengthRatio(float ratio) { impl_->ratio = ratio; }
float UILine::lengthRatio() const noexcept {
    if (impl_->ratio) {
        return *impl_->ratio;
    }
    if (const auto* style = styleAs<UILineStyle>()) {
        return style->lengthRatio;
    }
    return impl_->fallback.lengthRatio;
}

void UILine::update(float dt) { UIWidget::update(dt); }

void UILine::draw(RenderTarget& target, RenderStates states) const {
    (void)states;
    if (!isVisible()) {
        return;
    }
    const Rect content = contentRect();
    const float thickness = std::max(1.0f, lineThickness());
    const float ratio = std::clamp(lengthRatio(), 0.0f, 1.0f);
    const Color color = lineColor();
    if (impl_->orientation == Horizontal) {
        const float width = content.size.x * ratio;
        target.fillRect({{content.position.x + (content.size.x - width) * 0.5f,
                          content.position.y +
                              (content.size.y - thickness) * 0.5f},
                         {width, thickness}},
                        color);
    } else {
        const float height = content.size.y * ratio;
        target.fillRect({{content.position.x +
                              (content.size.x - thickness) * 0.5f,
                          content.position.y + (content.size.y - height) * 0.5f},
                         {thickness, height}},
                        color);
    }
}

}  // namespace loom::ui
