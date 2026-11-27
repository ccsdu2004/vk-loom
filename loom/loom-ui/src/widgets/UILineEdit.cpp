#include <loom_ext/ui/widgets/UILineEdit.h>

#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UILineEditStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <loom/Window.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {
namespace {

String encodeUtf8(const std::vector<std::uint32_t>& codepoints) {
    String result;
    for (std::uint32_t cp : codepoints) {
        if (cp < 0x80) {
            result.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return result;
}

}  // namespace

struct UILineEdit::Impl {
    std::vector<std::uint32_t> codepoints;
    String text;
    String placeholder;
    std::size_t cursor = 0;
    std::size_t max_length = 0;
    unsigned character_size = 0;
    bool read_only = false;
    bool active = false;
    float blink = 0.0f;
    bool caret_visible = true;
    Signal<const String&> text_changed;
    Signal<> enter_pressed;
    Signal<> focus_gained;
    Signal<> focus_lost;
    UILineEditStyle fallback;

    void syncText() { text = encodeUtf8(codepoints); }
};

UILineEdit::UILineEdit()
    : UIWidget(WidgetType::LineEdit), impl_(std::make_unique<Impl>()) {
    setSize({220.0f, 30.0f});
}

UILineEdit::~UILineEdit() = default;

void UILineEdit::setText(const String& text) {
    impl_->codepoints = text::decodeUtf8(text);
    impl_->cursor = impl_->codepoints.size();
    impl_->syncText();
    requestLayout();
}

const String& UILineEdit::text() const noexcept { return impl_->text; }
String UILineEdit::utf8Text() const { return impl_->text; }

void UILineEdit::clear() {
    if (impl_->codepoints.empty()) {
        return;
    }
    impl_->codepoints.clear();
    impl_->cursor = 0;
    impl_->syncText();
    requestLayout();
}

void UILineEdit::setCharacterSize(unsigned size) {
    if (impl_->character_size == size) {
        return;
    }
    impl_->character_size = size;
    requestLayout();
}

unsigned UILineEdit::characterSize() const noexcept {
    return impl_->character_size;
}

void UILineEdit::setPlaceholder(const String& text) {
    if (impl_->placeholder == text) {
        return;
    }
    impl_->placeholder = text;
    requestLayout();
}
const String& UILineEdit::placeholder() const noexcept {
    return impl_->placeholder;
}

void UILineEdit::setMaxLength(std::size_t max) { impl_->max_length = max; }
std::size_t UILineEdit::maxLength() const noexcept { return impl_->max_length; }
void UILineEdit::setReadOnly(bool read_only) { impl_->read_only = read_only; }
bool UILineEdit::readOnly() const noexcept { return impl_->read_only; }

void UILineEdit::setActive(bool active) {
    if (auto* ui_manager = manager()) {
        if (active) {
            ui_manager->setFocus(this);
        } else if (ui_manager->focusedWidget() == this) {
            ui_manager->setFocus(nullptr);
        }
        return;
    }
    impl_->active = active;
}
bool UILineEdit::isActive() const noexcept { return impl_->active; }
bool UILineEdit::isFocused() const {
    const UIManager* ui_manager = manager();
    return ui_manager != nullptr && ui_manager->focusedWidget() == this;
}

void UILineEdit::setCursorIndex(std::size_t index) {
    impl_->cursor = std::min(index, impl_->codepoints.size());
}
std::size_t UILineEdit::cursorIndex() const noexcept { return impl_->cursor; }

Signal<const String&>& UILineEdit::onTextChanged() noexcept {
    return impl_->text_changed;
}
Signal<>& UILineEdit::onEnterPressed() noexcept {
    return impl_->enter_pressed;
}
Signal<>& UILineEdit::onFocusGained() noexcept { return impl_->focus_gained; }
Signal<>& UILineEdit::onFocusLost() noexcept { return impl_->focus_lost; }

bool UILineEdit::acceptsFocus() const { return isEnabled(); }

void UILineEdit::handleFocusGained() {
    impl_->active = true;
    impl_->blink = 0.0f;
    impl_->caret_visible = true;
    impl_->focus_gained.emit();
}

void UILineEdit::handleFocusLost() {
    impl_->active = false;
    impl_->focus_lost.emit();
}

bool UILineEdit::processEvent(const Event& event) {
    if (!isVisible() || !isEnabled()) {
        return false;
    }
    if (const auto* press = event.getIf<Event::MouseButtonPressed>();
        press && press->button == Mouse::Button::Left) {
        const Vec2 point{static_cast<float>(press->position.x),
                         static_cast<float>(press->position.y)};
        if (contains(point)) {
            setActive(true);
            return true;
        }
    }

    if (!isFocused()) {
        return false;
    }

    if (const auto* text = event.getIf<Event::TextEntered>()) {
        if (!impl_->read_only && text->unicode >= 32 &&
            text->unicode != 127 &&
            (impl_->max_length == 0 ||
             impl_->codepoints.size() < impl_->max_length)) {
            impl_->codepoints.insert(
                impl_->codepoints.begin() +
                    static_cast<std::ptrdiff_t>(impl_->cursor),
                text->unicode);
            ++impl_->cursor;
            impl_->syncText();
            impl_->text_changed.emit(impl_->text);
        }
        return true;
    }

    if (const auto* key = event.getIf<Event::KeyPressed>()) {
        using loom::Key;
        const auto code = static_cast<Key>(key->code);
        switch (code) {
            case Key::Backspace:
                if (!impl_->read_only && impl_->cursor > 0) {
                    impl_->codepoints.erase(
                        impl_->codepoints.begin() +
                        static_cast<std::ptrdiff_t>(impl_->cursor - 1));
                    --impl_->cursor;
                    impl_->syncText();
                    impl_->text_changed.emit(impl_->text);
                }
                return true;
            case Key::Delete:
                if (!impl_->read_only &&
                    impl_->cursor < impl_->codepoints.size()) {
                    impl_->codepoints.erase(
                        impl_->codepoints.begin() +
                        static_cast<std::ptrdiff_t>(impl_->cursor));
                    impl_->syncText();
                    impl_->text_changed.emit(impl_->text);
                }
                return true;
            case Key::Left:
                if (impl_->cursor > 0) {
                    --impl_->cursor;
                }
                return true;
            case Key::Right:
                if (impl_->cursor < impl_->codepoints.size()) {
                    ++impl_->cursor;
                }
                return true;
            case Key::Home:
                impl_->cursor = 0;
                return true;
            case Key::End:
                impl_->cursor = impl_->codepoints.size();
                return true;
            case Key::Enter:
                impl_->enter_pressed.emit();
                if (auto* ui_manager = manager()) {
                    ui_manager->setFocus(nullptr);
                }
                return true;
            case Key::Escape:
                if (auto* ui_manager = manager()) {
                    ui_manager->setFocus(nullptr);
                }
                return true;
            default:
                return false;
        }
    }
    return false;
}

void UILineEdit::update(float dt) {
    UIWidget::update(dt);
    if (!isFocused()) {
        return;
    }
    impl_->blink += dt;
    const UILineEditStyle* style = styleAs<UILineEditStyle>();
    const float interval =
        style != nullptr ? style->caretBlinkInterval : 0.5f;
    if (impl_->blink >= interval) {
        impl_->blink = 0.0f;
        impl_->caret_visible = !impl_->caret_visible;
    }
}

Vec2 UILineEdit::naturalSize() const {
    const UILineEditStyle* style = styleAs<UILineEditStyle>();
    const UILineEditStyle& s = style != nullptr ? *style : impl_->fallback;
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    float width = 0.0f;
    if (text != nullptr) {
        TextRunStyle run_style;
        run_style.size = static_cast<int>(impl_->character_size != 0 ? impl_->character_size : s.fontSize);
        width = text->measure(
                        impl_->text.empty() ? impl_->placeholder : impl_->text,
                        run_style)
                    .width;
    }
    const float font_size = static_cast<float>(
        impl_->character_size != 0 ? impl_->character_size : s.fontSize);
    return {std::max(120.0f, width + s.paddingX * 4.0f),
            font_size + s.paddingY * 4.0f};
}

void UILineEdit::draw(RenderTarget& target, RenderStates states) const {
    (void)states;
    if (!isVisible()) {
        return;
    }
    const UILineEditStyle* style = styleAs<UILineEditStyle>();
    const UILineEditStyle& s = style != nullptr ? *style : impl_->fallback;
    const Rect bounds{position(), size()};
    const bool focused = isFocused();

    const Background* base = currentBackground();
    if (focused && !(base != nullptr && base->isTexture())) {
        s.focusFill.draw(target, bounds, RenderStates::Default);
    } else if (base != nullptr) {
        base->draw(target, bounds, RenderStates::Default);
    }

    const auto& outline =
        s.outlines.forState(static_cast<int>(currentState()));
    const Color border = focused ? s.focusRing : outline.color;
    const float thickness =
        focused ? std::max(1.5f, outline.thickness) : outline.thickness;
    const bool textured = base != nullptr && base->isTexture();
    if (!textured && thickness > 0.0f) {
        target.fillRect({{bounds.position.x, bounds.position.y},
                         {bounds.size.x, thickness}},
                        border);
        target.fillRect({{bounds.position.x, bounds.bottom() - thickness},
                         {bounds.size.x, thickness}},
                        border);
        target.fillRect({{bounds.position.x, bounds.position.y},
                         {thickness, bounds.size.y}},
                        border);
        target.fillRect({{bounds.right() - thickness, bounds.position.y},
                         {thickness, bounds.size.y}},
                        border);
    }

    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || !text->valid()) {
        return;
    }
    const Rect content = contentRect();
    TextRunStyle run_style;
    run_style.size = static_cast<int>(impl_->character_size != 0 ? impl_->character_size : s.fontSize);
    const bool empty = impl_->text.empty();
    run_style.color = empty && !focused
                          ? s.placeholderColor
                          : (focused ? s.focusText
                                     : s.textForState(
                                           static_cast<int>(currentState())));
    const String& shown = empty && !focused ? impl_->placeholder : impl_->text;
    if (!shown.empty()) {
        TextMetrics metrics = text->measure(shown, run_style);
        TextDrawCommand command;
        command.text = shown;
        command.rect = {{content.position.x + s.paddingX,
                         content.position.y +
                             (content.size.y - metrics.height) * 0.5f},
                        {metrics.width, metrics.height}};
        command.style = run_style;
        text->draw(target, command);
    }

    if (focused && impl_->caret_visible) {
        const std::vector<std::uint32_t> prefix(
            impl_->codepoints.begin(),
            impl_->codepoints.begin() +
                static_cast<std::ptrdiff_t>(impl_->cursor));
        float caret_x = content.position.x + s.paddingX;
        if (!prefix.empty()) {
            caret_x += text->measure(encodeUtf8(prefix), run_style).width;
        }
        target.fillRect({{std::floor(caret_x),
                          content.position.y + s.paddingY},
                         {s.caretWidth,
                          std::max(1.0f, content.size.y - s.paddingY * 2.0f)}},
                        s.caretColor);
    }
}

}  // namespace loom::ui
