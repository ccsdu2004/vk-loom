#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>

namespace loom::ui {

enum class ToastType : std::uint8_t {
    Info,
    Success,
    Warning,
    Error,
};

enum class ToastAnimation : std::uint8_t {
    Fade,
    SlideFromTop,
    SlideFromBottom,
};

struct ToastOptions {
    ToastType type = ToastType::Info;
    ToastAnimation animation = ToastAnimation::SlideFromTop;
    Vec2 offset{0.0f, 16.0f};
    float duration = 2.0f;
};

class LOOM_UI_API UIToast : public UIWidget {
public:
    UIToast();
    ~UIToast() override;

    void configure(String text, ToastOptions options = {});
    void start();
    bool isFinished() const noexcept;

    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
