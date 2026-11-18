#include <loom_ext/ui/style/UIPanelStyle.h>

#include <memory>

namespace loom::ui {

UIPanelStyle::UIPanelStyle() : UIWidgetStyle(WidgetType::Panel) {}

std::unique_ptr<UIWidgetStyle> UIPanelStyle::clone() const {
    return std::make_unique<UIPanelStyle>(*this);
}

std::unique_ptr<UIPanelStyle> UIPanelStyle::makeDefault() {
    return std::make_unique<UIPanelStyle>();
}

}  // namespace loom::ui
