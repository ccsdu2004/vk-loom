#include <loom_ext/ui/style/UILineStyle.h>

#include <memory>

namespace loom::ui {

UILineStyle::UILineStyle() : UIWidgetStyle(WidgetType::Line) {}

std::unique_ptr<UIWidgetStyle> UILineStyle::clone() const {
    return std::make_unique<UILineStyle>(*this);
}

std::unique_ptr<UILineStyle> UILineStyle::makeDefault() {
    return std::make_unique<UILineStyle>();
}

}  // namespace loom::ui
