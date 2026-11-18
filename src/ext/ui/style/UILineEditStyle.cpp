#include <loom_ext/ui/style/UILineEditStyle.h>

#include <memory>

namespace loom::ui {

UILineEditStyle::UILineEditStyle() : UIWidgetStyle(WidgetType::LineEdit) {}

std::unique_ptr<UIWidgetStyle> UILineEditStyle::clone() const {
    return std::make_unique<UILineEditStyle>(*this);
}

std::unique_ptr<UILineEditStyle> UILineEditStyle::makeDefault() {
    return std::make_unique<UILineEditStyle>();
}

}  // namespace loom::ui
