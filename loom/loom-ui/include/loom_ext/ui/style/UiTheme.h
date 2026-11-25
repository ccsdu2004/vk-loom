#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/Predef.h>
#include <loom_ext/ui/UiTypes.h>

#include <memory>
#include <string>
#include <string_view>

namespace loom::ui {

class UIManager;
class UIWidgetStyle;

/// XML theme table for base UIWidgetStyle values (per-state Backgrounds,
/// text colour, font key). Widget-specific style fields stay at their
/// compiled defaults until the theme format grows for them.
class LOOM_UI_API UiTheme {
public:
    UiTheme();
    ~UiTheme();

    UiTheme(UiTheme&&) noexcept;
    UiTheme& operator=(UiTheme&&) noexcept;
    UiTheme(const UiTheme&) = delete;
    UiTheme& operator=(const UiTheme&) = delete;

    bool loadFile(const std::string& path, std::string& error);
    bool saveFile(const std::string& path, std::string& error) const;

    void setStyle(WidgetType type, std::unique_ptr<UIWidgetStyle> style);
    const UIWidgetStyle* style(WidgetType type) const;
    void apply(UIManager& manager) const;
    void capture(const UIManager& manager);
    void clear();

    static const char* widgetTypeName(WidgetType type) noexcept;
    static WidgetType widgetTypeFromName(std::string_view name) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
