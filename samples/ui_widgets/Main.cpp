#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/Ui.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/glm.hpp>

#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

loom::ui::Color toColor(glm::vec4 color) {
    return loom::ui::Color{
        static_cast<std::uint8_t>(color.r * 255.0f),
        static_cast<std::uint8_t>(color.g * 255.0f),
        static_cast<std::uint8_t>(color.b * 255.0f),
        static_cast<std::uint8_t>(color.a * 255.0f)};
}

std::shared_ptr<loom::ui::UILabel> makeLabel(std::string text, int size,
                                             glm::vec4 color) {
    auto label = std::make_shared<loom::ui::UILabel>();
    label->setText(std::move(text));
    label->setCharacterSize(static_cast<unsigned>(size));
    label->setTextColor(toColor(color));
    return label;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    std::string theme_path =
        std::string(LOOM_DATA_DIR) + "/ui/theme.xml";
    CLI::App app{"Loom ui_widgets sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    app.add_option("--theme", theme_path, "Path to a UI theme XML");
    CLI11_PARSE(app, argc, argv);

    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {12, 13, 14, 16, 18, 24, 32};
    atlas_options.sample_text =
        "Loom UI Widgets Layout Labels Pictures Grid Row Column "
        "Theme Style Panel Card Hover Focus";
    auto atlas_result = loom::text::FontAtlas::load(font_path, atlas_options);
    if (!atlas_result) {
        std::fprintf(stderr, "%s\n", atlas_result.error().message.c_str());
        return 1;
    }
    atlas = std::move(*atlas_result);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: UI Widgets",
        .width = 1400,
        .height = 820,
        .resizable = false,
    });
    if (!window_result) {
        std::fprintf(stderr, "Window::create failed: %s\n",
                     window_result.error().message.c_str());
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result =
        loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::create failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    const auto load_texture = [&](const std::string& path) {
        using LoadedTexture = std::pair<loom::TextureOwner, glm::vec2>;
        auto imported = loom::importTexture(path);
        if (!imported) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         imported.error().message.c_str());
            return LoadedTexture{};
        }
        const glm::vec2 size{static_cast<float>(imported->desc.width),
                             static_cast<float>(imported->desc.height)};
        auto texture = renderer.createTexture(
            imported->desc, std::span<const std::byte>(imported->pixels));
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return LoadedTexture{};
        }
        return LoadedTexture{std::move(*texture), size};
    };

    auto [wall, wall_size] =
        load_texture(std::string(LOOM_DATA_DIR) + "/images/wall.png");
    auto [forest, forest_size] =
        load_texture(std::string(LOOM_DATA_DIR) + "/images/forest.png");
    auto [mountains, mountains_size] =
        load_texture(std::string(LOOM_DATA_DIR) + "/images/mountains.png");
    auto [swords, swords_size] =
        load_texture(std::string(LOOM_DATA_DIR) + "/images/crossed-swords.png");
    if (!wall || !forest || !mountains || !swords) {
        return 1;
    }

    loom::ui::UiRenderTarget ui(renderer);
    ui.setStencilEnabled(true);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }
    ui.textures().registerTexture("wall", wall.view(), wall_size);
    ui.textures().registerTexture("forest", forest.view(), forest_size);
    ui.textures().registerTexture("mountains", mountains.view(),
                                  mountains_size);
    ui.textures().registerTexture("swords", swords.view(), swords_size);

    std::vector<loom::TextureOwner> grey_textures;
    const auto register_grey = [&](const char* name) {
        auto loaded = load_texture(std::string(LOOM_DATA_DIR) +
                                   "/ui/grey-ui/" + name + ".png");
        if (!loaded.first) {
            return;
        }
        ui.textures().registerTexture(std::string("grey/") + name,
                                      loaded.first.view(), loaded.second);
        grey_textures.push_back(std::move(loaded.first));
    };
    for (const char* name : {"button_rectangle_depth_flat",
                             "button_rectangle_depth_gloss",
                             "button_rectangle_depth_border",
                             "button_rectangle_flat"}) {
        register_grey(name);
    }

    loom::ui::UiText ui_text(renderer, atlas);
    if (!ui_text.valid()) {
        std::fprintf(stderr, "UiText initialization failed\n");
        return 1;
    }

    loom::ui::UIManager ui_manager;
    ui_manager.setResourceRegistry(&ui.textures());
    ui_manager.setTextRenderer(&ui_text);
    loom::ui::UiTheme theme;
    std::string error;
    if (theme.loadFile(theme_path, error)) {
        theme.apply(ui_manager);
        // The grey skin already provides clear hover/pressed feedback. Keep
        // button geometry stable instead of applying the default hover-scale.
        for (loom::ui::WidgetType type :
             {loom::ui::WidgetType::Button, loom::ui::WidgetType::ImageButton}) {
            if (const auto* base = ui_manager.widgetStyle(type)) {
                auto style = base->clone();
                style->hoverScale = 1.0f;
                ui_manager.setWidgetStyle(type, std::move(style));
            }
        }
    } else {
        std::fprintf(stderr, "Theme load failed: %s\n", error.c_str());
    }

    auto content = std::make_shared<loom::ui::UIVBox>(10.0f);
    content->setPadding({0.0f, 0.0f});

    // The UIVBox is a layout only; keep its own fill transparent so the
    // panel body/title chrome is the only surface behind the children.
    loom::ui::UIWidgetStyle content_style(loom::ui::WidgetType::Box);
    content_style.normal =
        loom::ui::Background(loom::ui::Color{0, 0, 0, 0});
    content_style.hover = content_style.normal;
    content_style.pressed = content_style.normal;
    content->setStyle(&content_style);

    auto subtitle = makeLabel(
        "UIVBox + UIHBox + UIGridLayout + UIPicture + UILabel", 18,
        glm::vec4(0.48f, 0.78f, 1.0f, 1.0f));
    content->addWidget(subtitle);

    auto row = std::make_shared<loom::ui::UIHBox>(18.0f);
    const char* icon_keys[3] = {"forest", "mountains", "swords"};
    const char* icon_labels[3] = {"Forest", "Mountains", "Swords"};
    for (int i = 0; i < 3; ++i) {
        auto cell = std::make_shared<loom::ui::UIVBox>(8.0f);
        auto picture = std::make_shared<loom::ui::UIPicture>();
        picture->setTexture(icon_keys[i]);
        picture->setSize({96.0f, 96.0f});
        picture->setFitToSize(true);
        picture->setHoverEffect(false);
        cell->addWidget(picture);
        cell->addWidget(makeLabel(
            icon_labels[i], 18, glm::vec4(0.82f, 0.86f, 0.94f, 1.0f)));
        row->addWidget(cell);
    }
    content->addWidget(row);

    auto grid = std::make_shared<loom::ui::UIGridLayout>(2, 3, 12.0f);
    grid->setSize({420.0f, 140.0f});
    for (int i = 0; i < 6; ++i) {
        auto picture = std::make_shared<loom::ui::UIPicture>();
        picture->setTexture(icon_keys[i % 3]);
        picture->setFitToSize(true);
        picture->setHoverEffect(false);
        grid->addWidget(picture);
    }
    content->addWidget(grid);

    content->addWidget(makeLabel(
        "Controls", 18, glm::vec4(0.86f, 0.91f, 1.0f, 1.0f)));

    auto slider_row = std::make_shared<loom::ui::UIHBox>(12.0f);
    auto slider = std::make_shared<loom::ui::UISlider>();
    slider->setRange(0.0f, 100.0f);
    slider->setValue(35.0f);
    slider->setSize({220.0f, 30.0f});
    auto slider_value = makeLabel("Value: 35", 16,
                                  glm::vec4(0.72f, 0.86f, 1.0f, 1.0f));
    // Keep the value label box fixed so "Value: 9" -> "Value: 100" cannot
    // change the row layout or make the slider look shorter.
    slider_value->setSize({100.0f, 30.0f});
    slider->onValueChanged().connect([slider_value](float value) {
        slider_value->setText("Value: " +
                              std::to_string(static_cast<int>(value)));
    });
    auto combo = std::make_shared<loom::ui::UIComboBox>();
    combo->setUIManager(&ui_manager);
    combo->setItems({"Low", "Medium", "High"});
    combo->setSelectedIndex(1);
    combo->setSize({150.0f, 30.0f});
    slider_row->addWidget(slider);
    slider_row->addWidget(slider_value);
    slider_row->addWidget(combo);
    content->addWidget(slider_row);

    auto edit_row = std::make_shared<loom::ui::UIHBox>(12.0f);
    auto edit = std::make_shared<loom::ui::UILineEdit>();
    edit->setPlaceholder("Click and type...");
    edit->setCharacterSize(16);
    edit->setSize({260.0f, 30.0f});
    edit_row->addWidget(edit);
    edit_row->addWidget(makeLabel(
        "Focus the field and type; Enter commits.", 14,
        glm::vec4(0.64f, 0.70f, 0.80f, 1.0f)));
    content->addWidget(edit_row);
    auto progress = std::make_shared<loom::ui::UIProgressBar>();
    progress->setRange(0.0f, 100.0f);
    progress->setValue(62.0f);
    progress->setShowText(true);
    progress->setSize({360.0f, 18.0f});
    content->addWidget(progress);

    auto selection_row = std::make_shared<loom::ui::UIHBox>(28.0f);
    auto checks = std::make_shared<loom::ui::UIVBox>(6.0f);
    auto wireframe = std::make_shared<loom::ui::UICheckBox>();
    wireframe->setText("Wireframe");
    wireframe->setCharacterSize(16);
    wireframe->setSize({180.0f, 24.0f});
    auto grid_lines = std::make_shared<loom::ui::UICheckBox>();
    grid_lines->setText("Show grid");
    grid_lines->setCharacterSize(16);
    grid_lines->setChecked(true);
    grid_lines->setSize({180.0f, 24.0f});
    checks->addWidget(wireframe);
    checks->addWidget(grid_lines);

    auto radios = std::make_shared<loom::ui::UIVBox>(6.0f);
    auto radio_group = std::make_shared<loom::ui::UIRadioGroup>();
    const char* quality[] = {"Low", "Medium", "High"};
    for (const char* label : quality) {
        auto radio = radio_group->addButton(label);
        radio->setCharacterSize(16);
        radio->setSize({180.0f, 24.0f});
        radios->addWidget(radio);
    }
    radio_group->selectIndex(1);
    auto segments = std::make_shared<loom::ui::UISegmentedControl>();
    segments->addSegment("2D");
    segments->addSegment("3D");
    segments->addSegment("Auto");
    segments->setSelectedIndex(1);
    segments->setSize({220.0f, 30.0f});
    selection_row->addWidget(checks);
    selection_row->addWidget(radios);
    selection_row->addWidget(segments);
    content->addWidget(selection_row);

    auto separator = std::make_shared<loom::ui::UILine>();
    separator->setSize({740.0f, 1.0f});
    content->addWidget(separator);
    auto status = makeLabel("Clicks: 0", 16,
                            glm::vec4(0.72f, 0.82f, 0.96f, 1.0f));
    auto button = std::make_shared<loom::ui::UITextButton>();
    button->setText("Click me");
    button->setCharacterSize(16);
    button->setSize({140.0f, 40.0f});
    button->setPadding({12.0f, 8.0f});
    auto clicks = std::make_shared<int>(0);
    button->onClick().connect([&ui_manager, status, clicks] {
        ++(*clicks);
        status->setText("Clicks: " + std::to_string(*clicks));
        ui_manager.showToast(
            "Button clicked",
            loom::ui::ToastOptions{.type = loom::ui::ToastType::Success});
    });
    auto image_button = std::make_shared<loom::ui::UIImageButton>();
    image_button->setIcon("forest");
    image_button->setSize({48.0f, 48.0f});
    image_button->onClick().connect([&ui_manager] {
        ui_manager.showToast("Icon clicked",
                             loom::ui::ToastOptions{
                                 .type = loom::ui::ToastType::Info});
    });

    auto action_row = std::make_shared<loom::ui::UIHBox>(12.0f);
    action_row->addWidget(button);
    action_row->addWidget(image_button);
    action_row->addWidget(status);
    content->addWidget(action_row);

    auto footer = makeLabel(
        "The panel, picture cells and grid are laid out by the ported "
        "uwe::ui widget tree; text is drawn by UiText over the shared "
        "UI pass.",
        14, glm::vec4(0.64f, 0.70f, 0.80f, 1.0f));
    footer->setSizePolicy(loom::ui::SizePolicy::fixedWidth(720.0f));
    footer->setWrapEnabled(true);
    content->addWidget(footer);

    auto panel = std::make_shared<loom::ui::UIPanel>();
    panel->setPosition({60.0f, 40.0f});
    panel->setSize({800.0f, 720.0f});
    panel->setTitle("UI Widgets");
    panel->setContent(content);

    auto drag_content = std::make_shared<loom::ui::UIVBox>(4.0f);
    loom::ui::UIWidgetStyle drag_style(loom::ui::WidgetType::Box);
    drag_style.normal = loom::ui::Background(loom::ui::Color{0, 0, 0, 0});
    drag_style.hover = drag_style.normal;
    drag_style.pressed = drag_style.normal;
    drag_content->setStyle(&drag_style);
    drag_content->addWidget(makeLabel(
        "Drag by the title bar\nViewport clamp is active.", 14,
        glm::vec4(0.78f, 0.84f, 0.94f, 1.0f)));
    auto drag_panel = std::make_shared<loom::ui::UIPanel>();
    drag_panel->setPosition({880.0f, 700.0f});
    drag_panel->setSize({180.0f, 120.0f});
    drag_panel->setTitle("Drag panel");
    drag_panel->setContent(drag_content);
    drag_panel->setAutoFitContent(true);

    auto list = std::make_shared<loom::ui::UIListWidget>();
    list->setSize({160.0f, 340.0f});
    std::vector<std::string> layers;
    for (int i = 0; i < 24; ++i) {
        layers.push_back("Layer " + std::to_string(i + 1));
    }
    list->setItems(layers);
    auto list_panel = std::make_shared<loom::ui::UIPanel>();
    list_panel->setPosition({880.0f, 40.0f});
    list_panel->setSize({180.0f, 400.0f});
    list_panel->setTitle("Layers");
    list_panel->setContent(list);

    auto table = std::make_shared<loom::ui::UITableWidget>();
    table->setColumnCount(3);
    table->setColumnWidth(0, 70.0f);
    table->setColumnWidth(1, 45.0f);
    table->setColumnWidth(2, 45.0f);
    table->setHeader({"Name", "Qty", "State"});
    for (int i = 0; i < 18; ++i) {
        table->addRow({"Unit " + std::to_string(i + 1),
                       std::to_string((i % 7) + 1),
                       (i % 2) == 0 ? "Idle" : "Move"});
    }
    auto table_panel = std::make_shared<loom::ui::UIPanel>();
    table_panel->setPosition({880.0f, 450.0f});
    table_panel->setSize({180.0f, 240.0f});
    table_panel->setTitle("Table");
    table_panel->setContent(table);

    auto tree = std::make_shared<loom::ui::UITreeWidget>();
    auto* tree_root = tree->root();
    auto* scene = tree->addNode(tree_root, "Scene");
    tree->addNode(scene, "Terrain");
    auto* units = tree->addNode(scene, "Units");
    tree->addNode(units, "Infantry");
    tree->addNode(units, "Cavalry");
    tree->addNode(scene, "Lights");
    tree->setSelected(units);
    auto rich = std::make_shared<loom::ui::UIRichLabel>();
    *rich << loom::ui::Color{255, 220, 120, 255} << "Scene: "
          << loom::ui::Color{120, 220, 255, 255} << "Battlefield\n"
          << loom::ui::Color{200, 205, 215, 255}
          << "Trees, tables, lists and tabs share one widget tree.";
    auto tabs = std::make_shared<loom::ui::UITabWidget>();
    tabs->addTab("Tree", tree);
    tabs->addTab("Rich", rich);
    auto tree_panel = std::make_shared<loom::ui::UIPanel>();
    tree_panel->setPosition({1080.0f, 40.0f});
    tree_panel->setSize({260.0f, 400.0f});
    tree_panel->setTitle("Scene");
    tree_panel->setContent(tabs);

    auto context_menu = std::make_shared<loom::ui::UIContextMenu>();
    context_menu->addItem("Show toast", [&ui_manager] {
        ui_manager.showToast("Context action",
                             loom::ui::ToastOptions{
                                 .type = loom::ui::ToastType::Info});
    });
    context_menu->addItem("Clear status", [&ui_manager] {
        ui_manager.showToast("Cleared",
                             loom::ui::ToastOptions{
                                 .type = loom::ui::ToastType::Success});
    });
    context_menu->setZOrder(1000);
    ui_manager.addWidget(context_menu);
    ui_manager.addWidget(panel);
    ui_manager.addWidget(list_panel);
    ui_manager.addWidget(table_panel);
    ui_manager.addWidget(tree_panel);
    ui_manager.addWidget(drag_panel);
    panel->relayout();
    list_panel->relayout();
    table_panel->relayout();
    tree_panel->relayout();
    drag_panel->relayout();

    const uint32_t width = window.width();
    const uint32_t height = window.height();
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        auto depth = builder.createDepth(
            "ui_depth", {.format = loom::DepthFormat::D24S8});
        builder.write(depth);
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                for (const loom::ui::Event& event :
                     loom::ui::pollWindowEvents(window)) {
                    ui_manager.processEvent(event);
                }
                ui_manager.update(1.0f / 60.0f);

                ui.begin(width, height);
                ui.drawTexture({{0.0f, 0.0f},
                                {static_cast<float>(width),
                                 static_cast<float>(height)}},
                               wall.view(), {{0.0f, 0.0f}, {1.0f, 1.0f}},
                               loom::ui::Color{90, 100, 125, 255});
                ui_manager.draw(ui);
                ui.pushClipRounded({{690.0f, 610.0f}, {150.0f, 110.0f}},
                                  24.0f);
                ui.drawTexture({{690.0f, 610.0f}, {150.0f, 110.0f}},
                               forest.view(), {{0.0f, 0.0f}, {1.0f, 1.0f}},
                               loom::ui::Color::White);
                ui.popClip();
                ui.end(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [](const loom::FrameContext&) { return true; });
}
