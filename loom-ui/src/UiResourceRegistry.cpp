#include <loom_ext/ui/UiResourceRegistry.h>

namespace loom::ui {

void UiResourceRegistry::registerTexture(std::string_view key,
                                         TextureHandle texture, Vec2 size) {
    textures_[std::string(key)] = TextureInfo{texture, size};
}

void UiResourceRegistry::unregisterTexture(std::string_view key) {
    textures_.erase(std::string(key));
}

bool UiResourceRegistry::hasTexture(std::string_view key) const {
    return textures_.find(std::string(key)) != textures_.end();
}

TextureHandle UiResourceRegistry::texture(std::string_view key,
                                          Vec2* size) const {
    const auto it = textures_.find(std::string(key));
    if (it == textures_.end()) {
        if (size != nullptr) {
            *size = {0.0f, 0.0f};
        }
        return {};
    }
    if (size != nullptr) {
        *size = it->second.size;
    }
    return it->second.handle;
}

void UiResourceRegistry::registerFont(std::string_view key,
                                      const text::FontAtlas* atlas) {
    fonts_[std::string(key)] = atlas;
}

void UiResourceRegistry::unregisterFont(std::string_view key) {
    fonts_.erase(std::string(key));
}

const text::FontAtlas* UiResourceRegistry::font(
    std::string_view key) const {
    const auto it = fonts_.find(std::string(key));
    return it == fonts_.end() ? nullptr : it->second;
}

void UiResourceRegistry::clear() {
    textures_.clear();
    fonts_.clear();
}

}  // namespace loom::ui
