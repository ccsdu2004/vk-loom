#include <loom_ext/ui/style/UIProgressBarStyle.h>

#include <memory>

namespace loom::ui {

UIProgressBarStyle::UIProgressBarStyle()
    : UIWidgetStyle(WidgetType::ProgressBar) {}

std::unique_ptr<UIWidgetStyle> UIProgressBarStyle::clone() const {
    return std::make_unique<UIProgressBarStyle>(*this);
}

std::unique_ptr<UIProgressBarStyle> UIProgressBarStyle::makeDefault() {
    return std::make_unique<UIProgressBarStyle>();
}

}  // namespace loom::ui
