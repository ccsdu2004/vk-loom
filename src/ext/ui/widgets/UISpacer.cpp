#include <loom_ext/ui/widgets/UISpacer.h>

namespace loom::ui {

UISpacer::UISpacer() : UIWidget(WidgetType::Spacer) {
    setWidth(UIUnit::flex(1.0f));
    setHeight(UIUnit::flex(1.0f));
}

UISpacer::~UISpacer() = default;

void UISpacer::draw(RenderTarget& target, RenderStates states) const {
    (void)target;
    (void)states;
}

bool UISpacer::processEvent(const Event& event) {
    (void)event;
    return false;
}

bool UISpacer::contains(Vec2 point) const {
    (void)point;
    return false;
}

}  // namespace loom::ui
