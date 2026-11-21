#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>
#include <string>

namespace loom::ui {

class LOOM_UI_API UIImageButton : public UIWidget {
public:
    UIImageButton();
    ~UIImageButton() override;

    void setIcon(const std::string& textureKey);
    void setText(String text);
    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;

    Signal<>& onClick() noexcept;

    bool processEvent(const Event& event) override;
    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
