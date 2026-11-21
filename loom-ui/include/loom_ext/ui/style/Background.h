#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/Predef.h>
#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/style/UIColors.h>

#include <optional>
#include <string>

namespace loom::ui
{

/// Fill source for a widget style state: either a solid colour or a
/// texture from ResourceManager (referenced by atlas-compatible key).
///
/// Textures can carry a 9-patch (nine-slice) region: the optional middle
/// rectangle gives the non-stretchable border widths ({left, top, right,
/// bottom} in pixels, relative to the texture). When set, draw() slices
/// the texture into 9 quads -- corners keep their size, edges and the
/// centre stretch -- so rounded/outlined skins (MyGUI-style themes) stay
/// undistorted at any widget size. Without middle, the texture is
/// stretched as a whole.
///
/// Value type -- copy freely.  apply() sets the appropriate render
/// state on a Shape before drawing; draw() renders directly into a rect.
class LOOM_UI_API Background
{
public:
    Background() = default;

    /// Solid-colour background.
    explicit Background(Color color);

    /// Texture-based background (ResourceManager key, atlas-compatible).
    explicit Background(std::string textureKey);

    // -- Accessors ------------------------------------------------

    const Color& color() const noexcept { return color_; }
    Color& color() noexcept { return color_; }
    void setColor(Color c);

    const std::string& textureKey() const noexcept { return textureKey_; }
    bool isTexture() const noexcept { return !textureKey_.empty(); }

    // -- 9-patch --------------------------------------------------

    /// Border widths {left, top, right, bottom} in texture pixels.
    /// Setting a middle enables nine-slice rendering; pass an empty rect
    /// (or {0,0,0,0}) to disable it. Texture backgrounds without an
    /// explicit middle pick up the atlas region's `middle` attribute.
    void setMiddle(Rect middle);
    const std::optional<Rect>& middle() const noexcept { return middle_; }
    /// Resolved borders: explicit middle, else the atlas region's
    /// `middle` attribute (nullopt = no nine-slice).
    std::optional<Rect> resolvedMiddle() const;
    bool isNinePatch() const { return resolvedMiddle().has_value(); }

    // -- Assignment from colour -----------------------------------

    Background& operator=(Color c);

    // -- Serialization ---------------------------------------------

    /// Theme text form: "@atlasKey/region" selects the texture background,
    /// anything else is parsed as a hex colour (see ColorConverter).
    static Background fromString(const std::string& value);

    /// Inverse of fromString(): "@atlasKey/region" for textures, else
    /// "#RRGGBBAA" via ColorConverter.
    std::string toString() const;

    // -- Apply / draw ---------------------------------------------

    /// Set fill colour (solid) or texture+white fill (texture) on shape.
    /// 9-patch backgrounds fall back to the plain stretched texture.
    void apply(RoundedRectShape& shape) const;

    /// Draw into @p rect: solid colour, whole-texture stretch, or
    /// nine-slice when middle is set. Preferred over apply() for
    /// backgrounds that carry a middle region.
    void draw(RenderTarget& target, const Rect& rect,
              RenderStates states = RenderStates::Default) const;

    // -- Comparison -----------------------------------------------

    bool operator==(const Background& o) const;
    bool operator!=(const Background& o) const { return !(*this == o); }

private:
    Color color_{colors::kWidgetNormal};
    std::string textureKey_;
    std::optional<Rect> middle_;
};

} // namespace loom::ui
