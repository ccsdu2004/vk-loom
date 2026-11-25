#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <loom/ResourceHandle.h>

#include <memory>
#include <string>

namespace loom::ui {

/// Static image/icon widget. Texture keys resolve through the manager's
/// UiResourceRegistry; callers may also pass a TextureHandle directly.
class LOOM_UI_API UIPicture : public UIWidget {
public:
    UIPicture();
    ~UIPicture() override;

    void setTexture(const std::string& textureKey);
    void setTexture(TextureHandle texture, Vec2 size = {0.0f, 0.0f});

    /// Contain the texture in the widget's content rect (aspect preserved).
    void setFitToSize(bool fit);
    bool fitToSize() const noexcept;

    /// Resize the widget to the texture (optionally scaled).
    void setSizeFollowsImage(bool follow, float scale = 1.0f);
    bool sizeFollowsImage() const noexcept;

    void setHoverEffect(bool enabled);
    bool hoverEffect() const noexcept;

    void setSelected(bool selected);
    bool isSelected() const noexcept;

    void setTint(Color color);
    void clearTint();

    void setShadow(Color color, Vec2 offset = {1.0f, 1.0f});
    void clearShadow();

    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    Vec2 naturalSize() const override;

private:
    void resolveTexture() const;
    void applyTextureSize();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
