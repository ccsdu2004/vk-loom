#include <loom_ext/ui/widgets/UIScrollBar.h>

#include <loom_ext/ui/style/UIScrollBarStyle.h>

#include <algorithm>
#include <memory>

namespace loom::ui {

struct UIScrollBar::Impl {
    float content_size = 0.0f;
    float viewport_size = 0.0f;
};

UIScrollBar::UIScrollBar()
    : UISlider(WidgetType::ScrollBar), impl_(std::make_unique<Impl>()) {
    setOrientation(Orientation::Vertical);
    setSize({12.0f, 160.0f});
    setSliderStyle(*UIScrollBarStyle::makeDefault());
}

UIScrollBar::~UIScrollBar() = default;

void UIScrollBar::setScrollArea(float contentSize, float viewportSize) {
    impl_->content_size = std::max(0.0f, contentSize);
    impl_->viewport_size = std::max(0.0f, viewportSize);
    setRange(0.0f, std::max(0.0f, contentSize - viewportSize));
}

float UIScrollBar::contentSize() const noexcept { return impl_->content_size; }
float UIScrollBar::viewportSize() const noexcept { return impl_->viewport_size; }

void UIScrollBar::pageUp() {
    setValue(getValue() - impl_->viewport_size);
}

void UIScrollBar::pageDown() {
    setValue(getValue() + impl_->viewport_size);
}

float UIScrollBar::thumbLength() const {
    const float main_extent = getOrientation() == Orientation::Horizontal
                                  ? size().x
                                  : size().y;
    if (impl_->content_size <= impl_->viewport_size ||
        impl_->content_size <= 0.0f) {
        return main_extent;
    }
    const float ratio = impl_->viewport_size / impl_->content_size;
    return std::max(20.0f, main_extent * ratio);
}

void UIScrollBar::onTrackClicked(const Vec2& mouse_position,
                                 const Rect& content) {
    const float ratio =
        (mouse_position.y - content.position.y) / std::max(1.0f, content.size.y);
    if (ratio < getPercent() / 100.0f) {
        pageUp();
    } else {
        pageDown();
    }
}

}  // namespace loom::ui
