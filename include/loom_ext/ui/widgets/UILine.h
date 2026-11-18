#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>

namespace loom::ui {

class LOOM_UI_API UILine : public UIWidget {
public:
    enum Orientation { Horizontal, Vertical };

    UILine();
    ~UILine() override;

    void setOrientation(Orientation orientation);
    Orientation orientation() const noexcept;

    void setLineColor(Color color);
    Color lineColor() const noexcept;
    void setLineThickness(float thickness);
    float lineThickness() const noexcept;
    void setLengthRatio(float ratio);
    float lengthRatio() const noexcept;

    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
