#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <cstddef>
#include <memory>

namespace loom::ui {

class LOOM_UI_API UILineEdit : public UIWidget {
public:
    UILineEdit();
    ~UILineEdit() override;

    void setText(const String& text);
    const String& text() const noexcept;
    String utf8Text() const;
    void clear();

    void setCharacterSize(unsigned size);
    unsigned characterSize() const noexcept;

    void setPlaceholder(const String& text);
    const String& placeholder() const noexcept;

    void setMaxLength(std::size_t max);
    std::size_t maxLength() const noexcept;
    void setReadOnly(bool read_only);
    bool readOnly() const noexcept;

    void setActive(bool active);
    bool isActive() const noexcept;
    bool isFocused() const;

    void setCursorIndex(std::size_t index);
    std::size_t cursorIndex() const noexcept;

    Signal<const String&>& onTextChanged() noexcept;
    Signal<>& onEnterPressed() noexcept;
    Signal<>& onFocusGained() noexcept;
    Signal<>& onFocusLost() noexcept;

    Vec2 naturalSize() const override;
    void update(float dt) override;
    bool processEvent(const Event& event) override;
    void draw(RenderTarget& target, RenderStates states) const override;

    bool acceptsFocus() const override;
    void handleFocusGained() override;
    void handleFocusLost() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
