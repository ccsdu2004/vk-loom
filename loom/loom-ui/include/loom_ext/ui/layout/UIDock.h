#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/UIExport.h>

namespace loom::ui
{

enum class HAnchor
{
    None,
    Left,
    HCenter,
    Right
};

enum class VAnchor
{
    None,
    Top,
    VCenter,
    Bottom
};

struct LOOM_UI_API UIDock
{
    HAnchor hAnchor = HAnchor::None;
    VAnchor vAnchor = VAnchor::None;
    Vec2 offset{0.0f, 0.0f};

    static UIDock topLeft(Vec2 offset = {0, 0});
    static UIDock topCenter(Vec2 offset = {0, 0});
    static UIDock topRight(Vec2 offset = {0, 0});
    static UIDock bottomLeft(Vec2 offset = {0, 0});
    static UIDock bottomCenter(Vec2 offset = {0, 0});
    static UIDock bottomRight(Vec2 offset = {0, 0});
    static UIDock center(Vec2 offset = {0, 0});

    bool isDocked() const noexcept;
    Vec2 resolve(Vec2 widgetSize, Vec2 parentSize) const noexcept;
};

} // namespace loom::ui
