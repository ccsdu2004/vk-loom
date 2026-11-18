#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/widgets/UIWidget.h>

namespace loom::ui {

/// Invisible flex spacer that occupies layout space.
class LOOM_UI_API UISpacer : public UIWidget {
public:
    UISpacer();
    ~UISpacer() override;

    void draw(RenderTarget& target, RenderStates states) const override;
    bool processEvent(const Event& event) override;
    bool contains(Vec2 point) const override;
};

}  // namespace loom::ui
