#include <loom_ext/ui/style/UICheckBoxStyle.h>

#include <memory>

namespace loom::ui {

UICheckBoxStyle::UICheckBoxStyle() : UIWidgetStyle(WidgetType::CheckBox) {}

std::unique_ptr<UIWidgetStyle> UICheckBoxStyle::clone() const {
    return std::make_unique<UICheckBoxStyle>(*this);
}

std::unique_ptr<UICheckBoxStyle> UICheckBoxStyle::makeDefault() {
    return std::make_unique<UICheckBoxStyle>();
}

}  // namespace loom::ui
