#include <loom_ext/ui/layout/UIDock.h>

namespace loom::ui
{

UIDock UIDock::topLeft(Vec2 offset)     { return {HAnchor::Left,  VAnchor::Top,    offset}; }
UIDock UIDock::topCenter(Vec2 offset)   { return {HAnchor::HCenter, VAnchor::Top,   offset}; }
UIDock UIDock::topRight(Vec2 offset)    { return {HAnchor::Right, VAnchor::Top,    offset}; }
UIDock UIDock::bottomLeft(Vec2 offset)  { return {HAnchor::Left,  VAnchor::Bottom, offset}; }
UIDock UIDock::bottomCenter(Vec2 offset){ return {HAnchor::HCenter, VAnchor::Bottom, offset}; }
UIDock UIDock::bottomRight(Vec2 offset) { return {HAnchor::Right, VAnchor::Bottom, offset}; }
UIDock UIDock::center(Vec2 offset)      { return {HAnchor::HCenter, VAnchor::VCenter, offset}; }

bool UIDock::isDocked() const noexcept
{
    return hAnchor != HAnchor::None || vAnchor != VAnchor::None;
}

Vec2 UIDock::resolve(Vec2 widgetSize, Vec2 parentSize) const noexcept
{
    float x = offset.x;
    float y = offset.y;

    switch (hAnchor)
    {
    case HAnchor::HCenter:
        x += (parentSize.x - widgetSize.x) / 2.0f;
        break;
    case HAnchor::Right:
        x = parentSize.x - widgetSize.x - offset.x;
        break;
    default:
        break;
    }

    switch (vAnchor)
    {
    case VAnchor::VCenter:
        y += (parentSize.y - widgetSize.y) / 2.0f;
        break;
    case VAnchor::Bottom:
        y = parentSize.y - widgetSize.y - offset.y;
        break;
    default:
        break;
    }

    return {x, y};
}

} // namespace loom::ui
