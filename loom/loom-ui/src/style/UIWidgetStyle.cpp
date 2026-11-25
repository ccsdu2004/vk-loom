#include <loom_ext/ui/style/UIWidgetStyle.h>

#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>

namespace loom::ui {

UIWidgetStyle::UIWidgetStyle(WidgetType type) : type_(type) {
    // Non-interactive widgets must not tint on hover: unify the state
    // colours so pointer movement produces no feedback.
    if (!UIWidget::isInteractiveType(type)) {
        hover = normal;
        pressed = normal;
    }
}

std::unique_ptr<UIWidgetStyle> UIWidgetStyle::clone() const {
    return std::make_unique<UIWidgetStyle>(*this);
}

void UIWidgetStyle::writeXmlBlockFields(tinyxml2::XMLElement*,
                                        const UIWidgetStyle&) const {}

void UIWidgetStyle::readXmlBlockFields(const tinyxml2::XMLElement*) {}

}  // namespace loom::ui
