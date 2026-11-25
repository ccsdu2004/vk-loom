#include <loom_ext/ui/style/UIRadioButtonStyle.h>

#include <memory>

namespace loom::ui {

UIRadioButtonStyle::UIRadioButtonStyle()
    : UIWidgetStyle(WidgetType::RadioButton) {}

std::unique_ptr<UIWidgetStyle> UIRadioButtonStyle::clone() const {
    return std::make_unique<UIRadioButtonStyle>(*this);
}

std::unique_ptr<UIRadioButtonStyle> UIRadioButtonStyle::makeDefault() {
    return std::make_unique<UIRadioButtonStyle>();
}

}  // namespace loom::ui
