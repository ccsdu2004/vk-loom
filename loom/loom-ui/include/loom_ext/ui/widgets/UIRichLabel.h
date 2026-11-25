#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>

namespace loom::ui {

/// Rich text label with per-segment colour and font size.
class LOOM_UI_API UIRichLabel : public UIWidget {
public:
    UIRichLabel();
    ~UIRichLabel() override;

    UIRichLabel& operator<<(Color color);
    UIRichLabel& operator<<(const String& text);

    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;
    void clear();

    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
