#include <loom_ext/ui/style/UIScrollBarStyle.h>

#include <loom_ext/ui/style/UIColors.h>
#include <loom_ext/ui/style/UISizes.h>

#include <memory>

namespace loom::ui {

UIScrollBarStyle::UIScrollBarStyle() : UISliderStyle(WidgetType::ScrollBar) {
    trackFill = colors::kScrollbarTrack;
    normalThumb = colors::kScrollbarThumb;
    hoverThumb = colors::kScrollbarThumb;
    pressedThumb = colors::kScrollbarThumb;
    trackThickness = sizes::kScrollbarWidth;
    thumbWidth = sizes::kScrollbarWidth;
    thumbHeight = sizes::kScrollbarWidth;
}

std::unique_ptr<UIWidgetStyle> UIScrollBarStyle::clone() const {
    return std::make_unique<UIScrollBarStyle>(*this);
}

std::unique_ptr<UIScrollBarStyle> UIScrollBarStyle::makeDefault() {
    return std::make_unique<UIScrollBarStyle>();
}

}  // namespace loom::ui
