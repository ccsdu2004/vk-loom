#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>
#include <string>

namespace loom::ui {

class LOOM_UI_API UIProgressBar : public UIWidget {
public:
    UIProgressBar();
    ~UIProgressBar() override;

    void setRange(float min, float max);
    float minValue() const noexcept;
    float maxValue() const noexcept;

    void setValue(float value);
    void setImmediateValue(float value);
    float value() const noexcept;
    float ratio() const noexcept;

    void setIndeterminate(bool on);
    bool isIndeterminate() const noexcept;

    void setShowText(bool show);
    bool showText() const noexcept;
    void setTextFormat(std::string format);
    const std::string& textFormat() const noexcept;
    void setLabelText(std::string text);
    const std::string& labelText() const noexcept;
    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;
    void setTextColor(Color color);
    Color textColor() const noexcept;
    void setFillColor(Color color);
    Color fillColor() const noexcept;

    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
