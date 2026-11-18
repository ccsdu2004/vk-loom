#include <loom_ext/ui/widgets/UIPicture.h>

#include <loom_ext/ui/UiResourceRegistry.h>
#include <loom_ext/ui/style/UIPictureStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace loom::ui {

struct UIPicture::Impl {
    std::string texture_key;
    TextureHandle texture;
    Vec2 texture_size{0.0f, 0.0f};
    bool has_texture = false;
    bool selected = false;
    bool fit_to_size = false;
    bool size_follows_image = false;
    float size_follow_scale = 1.0f;
    bool hover_effect = true;
    bool has_tint_override = false;
    Color tint_override{255, 255, 255, 255};
    bool has_shadow = false;
    Color shadow_color{0, 0, 0, 150};
    Vec2 shadow_offset{1.0f, 1.0f};
};

UIPicture::UIPicture()
    : UIWidget(WidgetType::Picture), impl_(std::make_unique<Impl>()) {}

UIPicture::~UIPicture() = default;

void UIPicture::applyTextureSize() {
    const Vec2 size = impl_->texture_size * impl_->size_follow_scale;
    setSize(size);
    setWidth(UIUnit::px(size.x));
    setHeight(UIUnit::px(size.y));
}

void UIPicture::resolveTexture() const {
    if (impl_->has_texture || impl_->texture_key.empty()) {
        return;
    }
    const UIManager* ui_manager = manager();
    const UiResourceRegistry* registry =
        ui_manager != nullptr ? ui_manager->resourceRegistry() : nullptr;
    if (registry == nullptr) {
        return;
    }
    Vec2 size{0.0f, 0.0f};
    TextureHandle texture = registry->texture(impl_->texture_key, &size);
    if (!texture) {
        return;
    }
    impl_->texture = texture;
    impl_->texture_size = size;
    impl_->has_texture = true;
}

void UIPicture::setTexture(const std::string& textureKey) {
    if (impl_->texture_key == textureKey && impl_->has_texture) {
        return;
    }
    impl_->texture_key = textureKey;
    impl_->texture = {};
    impl_->texture_size = {0.0f, 0.0f};
    impl_->has_texture = false;
    resolveTexture();
    if (impl_->has_texture && impl_->size_follows_image) {
        applyTextureSize();
    }
    requestLayout();
}

void UIPicture::setTexture(TextureHandle texture, Vec2 size) {
    impl_->texture_key.clear();
    impl_->texture = texture;
    impl_->texture_size = size;
    impl_->has_texture = static_cast<bool>(texture);
    if (impl_->has_texture && impl_->size_follows_image) {
        applyTextureSize();
    }
    requestLayout();
}

void UIPicture::setFitToSize(bool fit) {
    if (impl_->fit_to_size == fit) {
        return;
    }
    impl_->fit_to_size = fit;
    requestLayout();
}

bool UIPicture::fitToSize() const noexcept { return impl_->fit_to_size; }

void UIPicture::setSizeFollowsImage(bool follow, float scale) {
    impl_->size_follows_image = follow;
    impl_->size_follow_scale = scale;
    if (follow) {
        resolveTexture();
        if (impl_->has_texture) {
            applyTextureSize();
        }
    }
    requestLayout();
}

bool UIPicture::sizeFollowsImage() const noexcept {
    return impl_->size_follows_image;
}

void UIPicture::setHoverEffect(bool enabled) {
    impl_->hover_effect = enabled;
}

bool UIPicture::hoverEffect() const noexcept { return impl_->hover_effect; }

void UIPicture::setSelected(bool selected) { impl_->selected = selected; }

bool UIPicture::isSelected() const noexcept { return impl_->selected; }

void UIPicture::setTint(Color color) {
    impl_->has_tint_override = true;
    impl_->tint_override = color;
}

void UIPicture::clearTint() { impl_->has_tint_override = false; }

void UIPicture::setShadow(Color color, Vec2 offset) {
    impl_->has_shadow = true;
    impl_->shadow_color = color;
    impl_->shadow_offset = offset;
}

void UIPicture::clearShadow() { impl_->has_shadow = false; }

void UIPicture::update(float dt) {
    UIWidget::update(dt);
    resolveTexture();
}

void UIPicture::draw(RenderTarget& target, RenderStates states) const {
    (void)states;
    resolveTexture();
    if (!impl_->has_texture) {
        return;
    }

    Rect destination{position(), size()};
    if (destination.size.x <= 0.0f || destination.size.y <= 0.0f) {
        destination.size = impl_->texture_size;
    }
    if (impl_->fit_to_size) {
        const Rect content = contentRect();
        if (impl_->texture_size.x > 0.0f && impl_->texture_size.y > 0.0f &&
            content.size.x > 0.0f && content.size.y > 0.0f) {
            const float scale =
                std::min(content.size.x / impl_->texture_size.x,
                         content.size.y / impl_->texture_size.y);
            const Vec2 scaled = impl_->texture_size * scale;
            destination = {
                {std::floor(content.position.x +
                            (content.size.x - scaled.x) * 0.5f),
                 std::floor(content.position.y +
                            (content.size.y - scaled.y) * 0.5f)},
                scaled};
        }
    }

    Color tint = Color::White;
    if (impl_->has_tint_override) {
        tint = impl_->tint_override;
    } else if (const auto* style = styleAs<UIPictureStyle>()) {
        tint = impl_->selected ? style->selectedTint : style->normalTint;
        if (!isEnabled()) {
            tint = style->disabledTint;
        }
    } else if (!isEnabled()) {
        tint = Color{128, 128, 128, 128};
    }

    if (impl_->hover_effect && isInteractiveType(widgetType())) {
        target.pushTransform(getHoverTransform());
    }
    if (impl_->has_shadow) {
        Rect shadow = destination;
        shadow.position += impl_->shadow_offset;
        target.drawTexture(shadow, impl_->texture,
                           {{0.0f, 0.0f}, {1.0f, 1.0f}},
                           impl_->shadow_color);
    }
    target.drawTexture(destination, impl_->texture,
                       {{0.0f, 0.0f}, {1.0f, 1.0f}}, tint);
    if (impl_->hover_effect && isInteractiveType(widgetType())) {
        target.popTransform();
    }
}

Vec2 UIPicture::naturalSize() const {
    if (!impl_->has_texture) {
        resolveTexture();
    }
    if (!impl_->has_texture) {
        return {0.0f, 0.0f};
    }
    if (impl_->size_follows_image) {
        return impl_->texture_size * impl_->size_follow_scale;
    }
    return impl_->texture_size;
}

}  // namespace loom::ui
