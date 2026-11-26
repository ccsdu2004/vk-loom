#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

namespace loom::ui {

/// Text label backed by the manager's UiText renderer. When no renderer is
/// installed (or the font atlas lacks the requested size) the label reports
/// a zero natural size and draws nothing.
class LOOM_UI_API UILabel : public UIWidget {
public:
    UILabel();
    ~UILabel() override;

    void setText(const String& text);
    const String& text() const noexcept;

    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;

    void setTextColor(Color color);
    Color textColor() const noexcept;

    void setAlignment(HAnchor align);
    HAnchor alignment() const noexcept;

    /// Character-wrap at the label's content width (default on).
    void setWrapEnabled(bool enabled);
    bool wrapEnabled() const noexcept;

    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;
    Vec2 naturalSizeForWidth(float crossSize) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
