#include <loom_ext/ui/style/UIPictureStyle.h>

#include <memory>

namespace loom::ui {

UIPictureStyle::UIPictureStyle() : UIWidgetStyle(WidgetType::Picture) {}

std::unique_ptr<UIWidgetStyle> UIPictureStyle::clone() const {
    return std::make_unique<UIPictureStyle>(*this);
}

std::unique_ptr<UIPictureStyle> UIPictureStyle::makeDefault() {
    return std::make_unique<UIPictureStyle>();
}

}  // namespace loom::ui
