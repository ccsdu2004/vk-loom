#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>

namespace loom::ui {

class LOOM_UI_API UITextButton : public UIWidget {
public:
    UITextButton();
    ~UITextButton() override;

    void setText(const String& text);
    const String& text() const noexcept;

    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;

    void setTextColor(Color color);
    Color textColor() const noexcept;

    void setAlignment(HAnchor align);
    HAnchor alignment() const noexcept;

    Signal<>& onClick() noexcept;
    Signal<>& onPressed() noexcept;
    Signal<>& onRightClick() noexcept;

    bool processEvent(const Event& event) override;
    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
