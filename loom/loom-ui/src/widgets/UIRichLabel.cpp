#include <loom_ext/ui/widgets/UIRichLabel.h>

#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace loom::ui {

struct UIRichLabel::Impl {
    struct Segment {
        String text;
        Color color{255, 255, 255, 255};
        unsigned size = 16;
    };
    std::vector<Segment> segments;
    Color current_color{255, 255, 255, 255};
    unsigned current_size = 16;
};

UIRichLabel::UIRichLabel()
    : UIWidget(WidgetType::Label), impl_(std::make_unique<Impl>()) {}

UIRichLabel::~UIRichLabel() = default;

UIRichLabel& UIRichLabel::operator<<(Color color) {
    impl_->current_color = color;
    return *this;
}

UIRichLabel& UIRichLabel::operator<<(const String& text) {
    if (!text.empty()) {
        impl_->segments.push_back(
            {text, impl_->current_color, impl_->current_size});
    }
    return *this;
}

void UIRichLabel::setCharacterSize(unsigned size) {
    impl_->current_size = size;
}

unsigned UIRichLabel::characterSize() const noexcept {
    return impl_->current_size;
}

void UIRichLabel::clear() { impl_->segments.clear(); }

void UIRichLabel::update(float dt) { UIWidget::update(dt); }

Vec2 UIRichLabel::naturalSize() const {
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr) {
        return {0.0f, 0.0f};
    }
    float max_width = 0.0f;
    float line_width = 0.0f;
    float line_height = 0.0f;
    float total_height = 0.0f;
    for (const auto& segment : impl_->segments) {
        TextRunStyle style;
        style.size = static_cast<int>(segment.size);
        std::size_t start = 0;
        while (start <= segment.text.size()) {
            const std::size_t newline = segment.text.find('\n', start);
            const std::size_t end = newline == String::npos
                                        ? segment.text.size()
                                        : newline;
            const String piece = segment.text.substr(start, end - start);
            if (!piece.empty()) {
                const TextMetrics metrics = text->measure(piece, style);
                line_width += metrics.width;
                line_height = std::max(line_height, metrics.height);
            }
            if (newline == String::npos) {
                break;
            }
            max_width = std::max(max_width, line_width);
            total_height += line_height;
            line_width = 0.0f;
            line_height = 0.0f;
            start = newline + 1;
            if (start > segment.text.size()) {
                break;
            }
        }
    }
    max_width = std::max(max_width, line_width);
    total_height += line_height;
    const Vec2 padding_size = padding();
    return {max_width + padding_size.x * 2.0f,
            total_height + padding_size.y * 2.0f};
}

void UIRichLabel::draw(RenderTarget& target, RenderStates states) const {
    (void)states;
    if (!isVisible()) {
        return;
    }
    const UIManager* ui_manager = manager();
    UiText* text = ui_manager != nullptr ? ui_manager->textRenderer() : nullptr;
    if (text == nullptr || !text->valid()) {
        return;
    }
    const Rect content = contentRect();
    float x = content.position.x;
    float line_top = content.position.y;
    float line_height = 0.0f;
    for (const auto& segment : impl_->segments) {
        TextRunStyle style;
        style.size = static_cast<int>(segment.size);
        style.color = segment.color;
        std::size_t start = 0;
        while (start <= segment.text.size()) {
            const std::size_t newline = segment.text.find('\n', start);
            const std::size_t end = newline == String::npos
                                        ? segment.text.size()
                                        : newline;
            const String piece = segment.text.substr(start, end - start);
            if (!piece.empty()) {
                const TextMetrics metrics = text->measure(piece, style);
                TextDrawCommand command;
                command.text = piece;
                command.rect = {{std::floor(x), line_top},
                                {metrics.width, metrics.height}};
                command.style = style;
                text->draw(target, command);
                x += metrics.width;
                line_height = std::max(line_height, metrics.height);
            }
            if (newline == String::npos) {
                break;
            }
            line_top += line_height;
            x = content.position.x;
            line_height = 0.0f;
            start = newline + 1;
            if (start > segment.text.size()) {
                break;
            }
        }
    }
}

}  // namespace loom::ui
