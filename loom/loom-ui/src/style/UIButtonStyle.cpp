#include <loom_ext/ui/style/UIButtonStyle.h>

#include <memory>

namespace loom::ui {

UIButtonStyle::UIButtonStyle(WidgetType type)
    : UIWidgetStyle(type), type_(type) {}

WidgetType UIButtonStyle::styleType() const { return type_; }

std::unique_ptr<UIWidgetStyle> UIButtonStyle::clone() const {
    return std::make_unique<UIButtonStyle>(*this);
}

std::unique_ptr<UIButtonStyle> UIButtonStyle::makeDefault(WidgetType type) {
    return std::make_unique<UIButtonStyle>(type);
}

}  // namespace loom::ui
