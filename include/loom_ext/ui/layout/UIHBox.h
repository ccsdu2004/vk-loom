#include <loom_ext/ui/UIExport.h>
#pragma once

#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/UiEvent.h>

#include <loom_ext/ui/layout/UIBox.h>

namespace loom::ui
{

class LOOM_UI_API UIHBox : public UIBox
{
public:
    explicit UIHBox(float spacing = 6.0f)
        : UIBox(BoxOrientation::Horizontal, spacing) {}
};

} // namespace loom::ui
