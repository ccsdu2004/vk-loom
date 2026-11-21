#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>

#include <loom/ResourceHandle.h>

#include <string>
#include <string_view>
#include <unordered_map>

namespace loom::text {
class FontAtlas;
}

namespace loom::ui {

/// Maps theme keys ("atlas/panel", "icon_attack", "ui/default") to loom
/// textures and font atlases. The registry does not own textures: callers
/// keep the owner alive while the key is registered.
class LOOM_UI_API UiResourceRegistry {
public:
    struct TextureInfo {
        TextureHandle handle;
        Vec2 size{0.0f, 0.0f};
    };

    void registerTexture(std::string_view key, TextureHandle texture,
                         Vec2 size = {0.0f, 0.0f});
    void unregisterTexture(std::string_view key);
    bool hasTexture(std::string_view key) const;

    TextureHandle texture(std::string_view key,
                          Vec2* size = nullptr) const;

    void registerFont(std::string_view key, const text::FontAtlas* atlas);
    void unregisterFont(std::string_view key);
    const text::FontAtlas* font(std::string_view key) const;

    void clear();

private:
    std::unordered_map<std::string, TextureInfo> textures_;
    std::unordered_map<std::string, const text::FontAtlas*> fonts_;
};

}  // namespace loom::ui
