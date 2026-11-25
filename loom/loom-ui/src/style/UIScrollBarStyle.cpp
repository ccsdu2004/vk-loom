#include <loom_ext/ui/style/UIScrollBarStyle.h>

#include <memory>

namespace loom::ui {

UIScrollBarStyle::UIScrollBarStyle() : UISliderStyle(WidgetType::ScrollBar) {}

std::unique_ptr<UIWidgetStyle> UIScrollBarStyle::clone() const {
    return std::make_unique<UIScrollBarStyle>(*this);
}

std::unique_ptr<UIScrollBarStyle> UIScrollBarStyle::makeDefault() {
    return std::make_unique<UIScrollBarStyle>();
}

}  // namespace loom::ui
