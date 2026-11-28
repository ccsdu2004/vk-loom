#include <loom_ext/ui/style/UiTheme.h>

#include <loom_ext/ui/style/Background.h>
#include <loom_ext/ui/style/UICheckBoxStyle.h>
#include <loom_ext/ui/style/UIRadioButtonStyle.h>
#include <loom_ext/ui/style/UISliderStyle.h>
#include <loom_ext/ui/style/UIWidgetStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <tinyxml2.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace loom::ui {
namespace {

struct WidgetTypeName {
    WidgetType type;
    const char* name;
};

constexpr std::array<WidgetTypeName, 27> kWidgetTypeNames{{
    {WidgetType::Label, "Label"},
    {WidgetType::Button, "Button"},
    {WidgetType::ImageButton, "ImageButton"},
    {WidgetType::ProgressBar, "ProgressBar"},
    {WidgetType::Slider, "Slider"},
    {WidgetType::ScrollBar, "ScrollBar"},
    {WidgetType::Table, "Table"},
    {WidgetType::Panel, "Panel"},
    {WidgetType::Line, "Line"},
    {WidgetType::Box, "Box"},
    {WidgetType::MiniMap, "MiniMap"},
    {WidgetType::StatsPanel, "StatsPanel"},
    {WidgetType::BattleResult, "BattleResult"},
    {WidgetType::Picture, "Picture"},
    {WidgetType::SegmentedControl, "SegmentedControl"},
    {WidgetType::TilePalette, "TilePalette"},
    {WidgetType::Spacer, "Spacer"},
    {WidgetType::List, "List"},
    {WidgetType::TabWidget, "TabWidget"},
    {WidgetType::CheckBox, "CheckBox"},
    {WidgetType::RadioButton, "RadioButton"},
    {WidgetType::LineEdit, "LineEdit"},
    {WidgetType::Toast, "Toast"},
    {WidgetType::Tree, "Tree"},
    {WidgetType::ComboBox, "ComboBox"},
    {WidgetType::CardItem, "CardItem"},
    {WidgetType::AttributeChart, "AttributeChart"},
}};

void writeBackground(tinyxml2::XMLElement& parent, const char* name,
                     const Background& background) {
    auto* element = parent.GetDocument()->NewElement(name);
    if (background.isTexture()) {
        element->SetAttribute("texture", background.textureKey().c_str());
    } else {
        element->SetAttribute("color", background.toString().c_str());
    }
    if (const std::optional<Rect> middle = background.resolvedMiddle()) {
        auto* middle_element = parent.GetDocument()->NewElement("middle");
        middle_element->SetAttribute("x", middle->position.x);
        middle_element->SetAttribute("y", middle->position.y);
        middle_element->SetAttribute("w", middle->size.x);
        middle_element->SetAttribute("h", middle->size.y);
        element->InsertEndChild(middle_element);
    }
    parent.InsertEndChild(element);
}

Background readBackground(const tinyxml2::XMLElement* element,
                          const Background& fallback) {
    if (element == nullptr) {
        return fallback;
    }
    Background result = fallback;
    if (const char* texture = element->Attribute("texture")) {
        result = Background(std::string(texture));
    } else if (const char* color = element->Attribute("color")) {
        result = Background::fromString(color);
    } else {
        const char* text = element->GetText();
        if (text != nullptr) {
            result = Background::fromString(text);
        }
    }
    if (const tinyxml2::XMLElement* middle =
            element->FirstChildElement("middle")) {
        result.setMiddle(Rect{{middle->FloatAttribute("x", 0.0f),
                               middle->FloatAttribute("y", 0.0f)},
                              {middle->FloatAttribute("w", 0.0f),
                               middle->FloatAttribute("h", 0.0f)}});
    }
    return result;
}

}  // namespace

struct UiTheme::Impl {
    std::unordered_map<int, std::unique_ptr<UIWidgetStyle>> styles;

    UIWidgetStyle* ensure(WidgetType type) {
        const int key = static_cast<int>(type);
        auto it = styles.find(key);
        if (it == styles.end()) {
            auto created = std::make_unique<UIWidgetStyle>(type);
            it = styles.emplace(key, std::move(created)).first;
        }
        return it->second.get();
    }
};

UiTheme::UiTheme() : impl_(std::make_unique<Impl>()) {}
UiTheme::~UiTheme() = default;
UiTheme::UiTheme(UiTheme&&) noexcept = default;
UiTheme& UiTheme::operator=(UiTheme&&) noexcept = default;

const char* UiTheme::widgetTypeName(WidgetType type) noexcept {
    for (const auto& entry : kWidgetTypeNames) {
        if (entry.type == type) {
            return entry.name;
        }
    }
    return "Label";
}

WidgetType UiTheme::widgetTypeFromName(std::string_view name) noexcept {
    for (const auto& entry : kWidgetTypeNames) {
        if (name == entry.name) {
            return entry.type;
        }
    }
    return WidgetType::Label;
}

void UiTheme::setStyle(WidgetType type,
                       std::unique_ptr<UIWidgetStyle> style) {
    impl_->styles[static_cast<int>(type)] = std::move(style);
}

const UIWidgetStyle* UiTheme::style(WidgetType type) const {
    const auto it = impl_->styles.find(static_cast<int>(type));
    return it != impl_->styles.end() ? it->second.get() : nullptr;
}

void UiTheme::clear() { impl_->styles.clear(); }

void UiTheme::apply(UIManager& manager) const {
    for (const auto& [key, style] : impl_->styles) {
        if (!style) {
            continue;
        }
        const WidgetType type = static_cast<WidgetType>(key);
        // Preserve widget-specific fields (outlines, slider metrics, panel
        // chrome, ...) by merging the theme's base fields into the style
        // the manager already resolved for this type.
        std::unique_ptr<UIWidgetStyle> merged;
        if (const UIWidgetStyle* current = manager.widgetStyle(type)) {
            merged = current->clone();
        } else {
            merged = style->clone();
        }
        merged->normal = style->normal;
        merged->hover = style->hover;
        merged->pressed = style->pressed;
        merged->disabled = style->disabled;
        merged->checked = style->checked;
        if (auto* cb = dynamic_cast<UICheckBoxStyle*>(merged.get())) {
            cb->normalFill = style->normal;
            cb->hoverFill = style->hover;
            cb->pressedFill = style->pressed;
            cb->disabledFill = style->disabled;
            if (style->checked) cb->checkedFill = *style->checked;
        } else if (auto* rb = dynamic_cast<UIRadioButtonStyle*>(merged.get())) {
            rb->normalFill = style->normal;
            rb->hoverFill = style->hover;
            rb->pressedFill = style->pressed;
            rb->disabledFill = style->disabled;
            if (style->checked) rb->checkedFill = *style->checked;
        } else if (auto* slider = dynamic_cast<UISliderStyle*>(merged.get());
                   slider != nullptr && type == WidgetType::ScrollBar) {
            slider->trackFill = style->normal;
            slider->normalThumb = style->hover;
            slider->hoverThumb = style->hover;
            slider->pressedThumb = style->pressed;
        }
        merged->normalText = style->normalText;
        merged->hoverText = style->hoverText;
        merged->pressedText = style->pressedText;
        merged->disabledText = style->disabledText;
        merged->textColor = style->textColor;
        if (style->textColor) {
            // <textColor> is the generic theme text colour. Give it the
            // per-state button/checkbox text slots as well so light skins do
            // not inherit the default white hover/pressed text.
            merged->normalText = *style->textColor;
            merged->hoverText = *style->textColor;
            merged->pressedText = *style->textColor;
        }
        merged->fontKey = style->fontKey;
        manager.setWidgetStyle(type, std::move(merged));
    }
}

void UiTheme::capture(const UIManager& manager) {
    impl_->styles.clear();
    for (const auto& entry : kWidgetTypeNames) {
        if (const UIWidgetStyle* style = manager.widgetStyle(entry.type)) {
            impl_->styles[static_cast<int>(entry.type)] = style->clone();
        }
    }
}

bool UiTheme::loadFile(const std::string& path, std::string& error) {
    tinyxml2::XMLDocument document;
    if (document.LoadFile(path.c_str()) != tinyxml2::XML_SUCCESS) {
        error = "UiTheme: cannot open '" + path + "'";
        return false;
    }
    const tinyxml2::XMLElement* root = document.RootElement();
    if (root == nullptr || std::string(root->Name()) != "ui") {
        error = "UiTheme: root element must be <ui>";
        return false;
    }

    Impl next;
    for (const tinyxml2::XMLElement* element = root->FirstChildElement();
         element != nullptr; element = element->NextSiblingElement()) {
        if (std::string(element->Name()) != "style") {
            continue;
        }
        const char* type_name = element->Attribute("type");
        if (type_name == nullptr) {
            error = "UiTheme: <style> missing type";
            return false;
        }
        const WidgetType type = widgetTypeFromName(type_name);
        if (std::string(widgetTypeName(type)) != type_name) {
            error = "UiTheme: unknown style type '" + std::string(type_name) +
                    "'";
            return false;
        }
        UIWidgetStyle* style = next.ensure(type);
        style->normal = readBackground(element->FirstChildElement("normal"),
                                       style->normal);
        style->hover = readBackground(element->FirstChildElement("hover"),
                                      style->hover);
        style->pressed = readBackground(element->FirstChildElement("pressed"),
                                        style->pressed);
        style->disabled = readBackground(element->FirstChildElement("disabled"),
                                         style->disabled);
        if (const auto* checked = element->FirstChildElement("checked")) {
            style->checked = readBackground(checked, Background{});
        }
        if (const tinyxml2::XMLElement* text_color =
                element->FirstChildElement("textColor")) {
            if (const char* value = text_color->Attribute("color")) {
                style->textColor = Background::fromString(value).color();
            }
        }
        if (const tinyxml2::XMLElement* font = element->FirstChildElement(
                "fontKey")) {
            style->fontKey = font->GetText() != nullptr ? font->GetText() : "";
        }
    }
    impl_ = std::make_unique<Impl>(std::move(next));
    return true;
}

bool UiTheme::saveFile(const std::string& path, std::string& error) const {
    tinyxml2::XMLDocument document;
    auto* root = document.NewElement("ui");
    document.InsertFirstChild(root);
    for (const auto& [key, style] : impl_->styles) {
        if (!style) {
            continue;
        }
        auto* element = document.NewElement("style");
        element->SetAttribute("type", widgetTypeName(
                                          static_cast<WidgetType>(key)));
        writeBackground(*element, "normal", style->normal);
        writeBackground(*element, "hover", style->hover);
        writeBackground(*element, "pressed", style->pressed);
        writeBackground(*element, "disabled", style->disabled);
        if (style->checked) {
            writeBackground(*element, "checked", *style->checked);
        }
        if (style->textColor) {
            auto* text = document.NewElement("textColor");
            text->SetAttribute("color",
                               Background(*style->textColor).toString().c_str());
            element->InsertEndChild(text);
        }
        if (!style->fontKey.empty()) {
            auto* font = document.NewElement("fontKey");
            font->SetText(style->fontKey.c_str());
            element->InsertEndChild(font);
        }
        root->InsertEndChild(element);
    }
    if (document.SaveFile(path.c_str()) != tinyxml2::XML_SUCCESS) {
        error = "UiTheme: cannot write '" + path + "'";
        return false;
    }
    return true;
}

}  // namespace loom::ui
