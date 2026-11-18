#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>

namespace loom::ui {

class UIRadioGroup;

class LOOM_UI_API UIRadioButton : public UIWidget {
public:
    explicit UIRadioButton(std::shared_ptr<UIRadioGroup> group = nullptr);
    ~UIRadioButton() override;

    void setText(const String& text);
    const String& text() const noexcept;
    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;

    void setChecked(bool checked);
    bool isChecked() const noexcept;

    void setGroup(std::shared_ptr<UIRadioGroup> group);
    const std::shared_ptr<UIRadioGroup>& group() const noexcept;

    Signal<bool>& onToggled() noexcept;

    Vec2 naturalSize() const override;
    bool processEvent(const Event& event) override;
    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
