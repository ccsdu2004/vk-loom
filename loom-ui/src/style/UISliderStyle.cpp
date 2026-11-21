#include <loom_ext/ui/style/UISliderStyle.h>

#include <memory>

namespace loom::ui {

UISliderStyle::UISliderStyle(WidgetType type) : UIWidgetStyle(type) {}

std::unique_ptr<UIWidgetStyle> UISliderStyle::clone() const {
    return std::make_unique<UISliderStyle>(*this);
}

std::unique_ptr<UISliderStyle> UISliderStyle::makeDefault() {
    return std::make_unique<UISliderStyle>();
}

}  // namespace loom::ui
