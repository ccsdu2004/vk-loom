#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/Ui.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    std::string theme_path = std::string(LOOM_DATA_DIR) + "/ui/theme.xml";
    CLI::App app{"Loom UI collection widgets review"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    app.add_option("--theme", theme_path, "Path to a UI theme XML");
    CLI11_PARSE(app, argc, argv);

    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {18};
    atlas_options.sample_text = "Button";
    auto atlas_result = loom::text::FontAtlas::load(font_path, atlas_options);
    if (!atlas_result) {
        std::fprintf(stderr, "%s\n", atlas_result.error().message.c_str());
        return 1;
    }
    atlas = std::move(*atlas_result);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: UI Widget Tabs",
        .width = 960,
        .height = 540,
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

    loom::ui::UiRenderTarget ui(renderer);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    std::vector<loom::TextureOwner> textures;
    const auto registerTexture = [&](const char* name) {
        const std::string path =
            std::string(LOOM_DATA_DIR) + "/ui/blue-ui/" + name + ".png";
        auto image = loom::importTexture(path);
        if (!image) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         image.error().message.c_str());
            return;
        }
        auto created = renderer.createTexture(
            image->desc, std::span<const std::byte>(image->pixels));
        if (!created) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         created.error().message.c_str());
            return;
        }
        textures.push_back(std::move(*created));
        ui.textures().registerTexture(
            std::string("blue/") + name, textures.back().view(),
            {static_cast<float>(image->desc.width),
             static_cast<float>(image->desc.height)});
    };
    for (const char* name : {"button_rectangle_flat",
                             "button_rectangle_gloss",
                             "check_square_grey",
                             "check_square_color_checkmark",
                             "check_round_grey",
                             "check_round_round_circle"}) {
        registerTexture(name);
    }
    const auto registerTextureFile = [&](const std::string& key,
                                         const std::string& path) {
        auto image = loom::importTexture(path);
        if (!image) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         image.error().message.c_str());
            return;
        }
        auto created = renderer.createTexture(
            image->desc, std::span<const std::byte>(image->pixels));
        if (!created) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         created.error().message.c_str());
            return;
        }
        textures.push_back(std::move(*created));
        ui.textures().registerTexture(
            key, textures.back().view(),
            {static_cast<float>(image->desc.width),
             static_cast<float>(image->desc.height)});
    };
    registerTextureFile("icon/smile",
                        std::string(LOOM_DATA_DIR) + "/images/smile.png");
    registerTextureFile("image/forest",
                        std::string(LOOM_DATA_DIR) + "/images/forest.png");
    registerTextureFile("image/mountains",
                        std::string(LOOM_DATA_DIR) + "/images/mountains.png");
    registerTextureFile("image/wall",
                        std::string(LOOM_DATA_DIR) + "/images/wall.png");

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
    if (!theme.loadFile(theme_path, error)) {
        std::fprintf(stderr, "Theme load failed: %s\n", error.c_str());
        return 1;
    }
    theme.apply(ui_manager);
    for (loom::ui::WidgetType type :
         {loom::ui::WidgetType::CheckBox, loom::ui::WidgetType::RadioButton}) {
        if (const auto* base = ui_manager.widgetStyle(type)) {
            auto style = base->clone();
            if (auto* cb = dynamic_cast<loom::ui::UICheckBoxStyle*>(style.get())) {
                cb->indicatorSize = 40.0f;
                cb->indicatorGap = 10.0f;
            } else if (auto* rb =
                           dynamic_cast<loom::ui::UIRadioButtonStyle*>(style.get())) {
                rb->indicatorSize = 40.0f;
                rb->indicatorGap = 10.0f;
            }
            ui_manager.setWidgetStyle(type, std::move(style));
        }
    }

    const auto makeLabel = [](const std::string& text, unsigned size) {
        auto label = std::make_shared<loom::ui::UILabel>();
        label->setText(text);
        label->setCharacterSize(size);
        label->setTextColor(loom::ui::Color{214, 220, 232, 255});
        return label;
    };
    const auto makePage = [] {
        auto page = std::make_shared<loom::ui::UIVBox>(10.0f);
        page->setPadding({16.0f, 12.0f});
        page->setDrawBackground(false);
        return page;
    };
    const auto makeRow = [](float spacing, float height) {
        auto row = std::make_shared<loom::ui::UIHBox>(spacing);
        row->setDrawBackground(false);
        row->setSizePolicy(loom::ui::SizePolicy::fixed(880.0f, height));
        return row;
    };

    auto buttons_page = makePage();
    buttons_page->addWidget(
        makeLabel("Buttons: UITextButton and UIImageButton", 18));
    auto button_row = makeRow(12.0f, 40.0f);
    auto normal_button = std::make_shared<loom::ui::UITextButton>();
    normal_button->setText("Normal");
    normal_button->setCharacterSize(18);
    normal_button->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 40.0f));
    auto long_button = std::make_shared<loom::ui::UITextButton>();
    long_button->setText("Longer Button");
    long_button->setCharacterSize(18);
    long_button->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 40.0f));
    auto disabled_button = std::make_shared<loom::ui::UITextButton>();
    disabled_button->setText("Disabled");
    disabled_button->setCharacterSize(18);
    disabled_button->setEnabled(false);
    disabled_button->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 40.0f));
    button_row->addWidget(normal_button);
    button_row->addWidget(long_button);
    button_row->addWidget(disabled_button);
    buttons_page->addWidget(button_row);

    auto icon_row = makeRow(14.0f, 96.0f);
    auto icon_button = std::make_shared<loom::ui::UIImageButton>();
    icon_button->setIcon("icon/smile");
    icon_button->setSizePolicy(
        loom::ui::SizePolicy::fixed(96.0f, 96.0f));
    icon_row->addWidget(icon_button);
    icon_row->addWidget(makeLabel("UIImageButton (icon only)", 15));
    buttons_page->addWidget(icon_row);

    auto text_page = makePage();
    text_page->addWidget(makeLabel("Text: UILabel and UILineEdit", 18));
    auto description = makeLabel(
        "Labels wrap at their content width. Line edits support focus, "
        "cursor movement, and Enter commits.", 15);
    description->setSizePolicy(
        loom::ui::SizePolicy::fixed(880.0f, 48.0f));
    text_page->addWidget(description);
    auto edit_row = makeRow(12.0f, 40.0f);
    auto edit = std::make_shared<loom::ui::UILineEdit>();
    edit->setPlaceholder("Click and type...");
    edit->setCharacterSize(16);
    edit->setSizePolicy(loom::ui::SizePolicy::fixed(430.0f, 40.0f));
    auto read_only = std::make_shared<loom::ui::UILineEdit>();
    read_only->setText("Read only");
    read_only->setReadOnly(true);
    read_only->setCharacterSize(16);
    read_only->setSizePolicy(loom::ui::SizePolicy::fixed(430.0f, 40.0f));
    edit_row->addWidget(edit);
    edit_row->addWidget(read_only);
    text_page->addWidget(edit_row);

    auto toggles_page = makePage();
    toggles_page->addWidget(
        makeLabel("Toggles: UICheckBox and UIRadioButton", 18));
    const auto makeCheck = [](const char* text, bool checked, bool enabled) {
        auto check = std::make_shared<loom::ui::UICheckBox>();
        check->setText(text);
        check->setCharacterSize(18);
        check->setChecked(checked);
        check->setEnabled(enabled);
        check->setSizePolicy(
            loom::ui::SizePolicy::fixed(280.0f, 44.0f));
        return check;
    };
    auto check_row = makeRow(12.0f, 44.0f);
    check_row->addWidget(makeCheck("Unchecked", false, true));
    check_row->addWidget(makeCheck("Checked", true, true));
    check_row->addWidget(makeCheck("Disabled", false, false));
    toggles_page->addWidget(check_row);

    auto radio_row = makeRow(12.0f, 44.0f);
    auto radio_group = std::make_shared<loom::ui::UIRadioGroup>();
    for (const char* label : {"Radio A", "Radio B", "Radio C"}) {
        auto radio = radio_group->addButton(label);
        radio->setCharacterSize(18);
        radio->setSizePolicy(
            loom::ui::SizePolicy::fixed(280.0f, 44.0f));
        radio_row->addWidget(radio);
    }
    radio_group->selectIndex(0);
    toggles_page->addWidget(radio_row);

    auto sliders_page = makePage();
    sliders_page->addWidget(
        makeLabel("Sliders: UISlider, UIProgressBar, UIScrollBar", 18));
    auto slider_row = makeRow(16.0f, 40.0f);
    auto slider_a = std::make_shared<loom::ui::UISlider>();
    slider_a->setRange(0.0f, 100.0f);
    slider_a->setValue(35.0f);
    slider_a->setSizePolicy(
        loom::ui::SizePolicy::fixed(430.0f, 40.0f));
    auto slider_b = std::make_shared<loom::ui::UISlider>();
    slider_b->setRange(0.0f, 100.0f);
    slider_b->setValue(72.0f);
    slider_b->setSizePolicy(
        loom::ui::SizePolicy::fixed(430.0f, 40.0f));
    slider_row->addWidget(slider_a);
    slider_row->addWidget(slider_b);
    sliders_page->addWidget(slider_row);

    auto progress = std::make_shared<loom::ui::UIProgressBar>();
    progress->setRange(0.0f, 100.0f);
    progress->setValue(64.0f);
    progress->setShowText(true);
    progress->setCharacterSize(16);
    progress->setSizePolicy(
        loom::ui::SizePolicy::fixed(880.0f, 36.0f));
    sliders_page->addWidget(progress);

    auto scroll_row = makeRow(24.0f, 120.0f);
    auto horizontal_bar = std::make_shared<loom::ui::UIScrollBar>();
    horizontal_bar->setOrientation(loom::ui::UISlider::Orientation::Horizontal);
    horizontal_bar->setScrollArea(1200.0f, 360.0f);
    horizontal_bar->setValue(360.0f);
    horizontal_bar->setSizePolicy(
        loom::ui::SizePolicy::fixed(600.0f, 28.0f));
    auto vertical_bar = std::make_shared<loom::ui::UIScrollBar>();
    vertical_bar->setOrientation(loom::ui::UISlider::Orientation::Vertical);
    vertical_bar->setScrollArea(800.0f, 300.0f);
    vertical_bar->setValue(200.0f);
    vertical_bar->setSizePolicy(
        loom::ui::SizePolicy::fixed(28.0f, 120.0f));
    scroll_row->addWidget(horizontal_bar);
    scroll_row->addWidget(vertical_bar);
    sliders_page->addWidget(scroll_row);

    auto collections_page = makePage();
    collections_page->addWidget(makeLabel("Collections: List, Table, Tree", 18));
    auto collections_row = makeRow(12.0f, 230.0f);
    auto list = std::make_shared<loom::ui::UIListWidget>();
    list->setItems({"Alpha", "Beta", "Gamma", "Delta"});
    auto list_panel = std::make_shared<loom::ui::UIPanel>();
    list_panel->setTitle("List");
    list_panel->setContent(list);
    list_panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 230.0f));
    auto table = std::make_shared<loom::ui::UITableWidget>();
    table->setColumnCount(2);
    table->setColumnWidth(0, 120.0f);
    table->setColumnWidth(1, 90.0f);
    table->setHeader({"Name", "Value"});
    table->addRow({"One", "10"});
    table->addRow({"Two", "20"});
    table->addRow({"Three", "30"});
    table->addRow({"Four", "40"});
    auto table_panel = std::make_shared<loom::ui::UIPanel>();
    table_panel->setTitle("Table");
    table_panel->setContent(table);
    table_panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 230.0f));
    auto tree = std::make_shared<loom::ui::UITreeWidget>();
    auto* root = tree->root();
    auto* scene = tree->addNode(root, "Scene");
    tree->addNode(scene, "Terrain");
    auto* units = tree->addNode(scene, "Units");
    tree->addNode(units, "Infantry");
    tree->addNode(units, "Cavalry");
    tree->setSelected(units);
    auto tree_panel = std::make_shared<loom::ui::UIPanel>();
    tree_panel->setTitle("Tree");
    tree_panel->setContent(tree);
    tree_panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 230.0f));
    collections_row->addWidget(list_panel);
    collections_row->addWidget(table_panel);
    collections_row->addWidget(tree_panel);
    collections_page->addWidget(collections_row);

    auto panels_page = makePage();
    panels_page->addWidget(
        makeLabel("Panels: UIPanel and UIComboBox", 18));
    auto panels_row = makeRow(16.0f, 200.0f);
    auto content = std::make_shared<loom::ui::UILabel>();
    content->setText("Panel content");
    content->setCharacterSize(18);
    auto panel = std::make_shared<loom::ui::UIPanel>();
    panel->setTitle("Panel");
    panel->setContent(content);
    panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(420.0f, 200.0f));
    auto side = std::make_shared<loom::ui::UIVBox>(10.0f);
    side->setDrawBackground(false);
    side->setSizePolicy(
        loom::ui::SizePolicy::fixed(430.0f, 200.0f));
    side->addWidget(makeLabel("ComboBox", 16));
    auto combo = std::make_shared<loom::ui::UIComboBox>();
    combo->setUIManager(&ui_manager);
    combo->setItems({"Low", "Medium", "High"});
    combo->setSelectedIndex(1);
    combo->setSizePolicy(
        loom::ui::SizePolicy::fixed(430.0f, 42.0f));
    side->addWidget(combo);
    side->addWidget(makeLabel("Each tab covers one widget class.", 14));
    panels_row->addWidget(panel);
    panels_row->addWidget(side);
    panels_page->addWidget(panels_row);

    auto segments_page = makePage();
    segments_page->addWidget(
        makeLabel("Segments: UISegmentedControl", 18));
    auto segment_row = makeRow(16.0f, 40.0f);
    auto segments = std::make_shared<loom::ui::UISegmentedControl>();
    segments->addSegment("Day");
    segments->addSegment("Week");
    segments->addSegment("Month");
    segments->setSelectedIndex(1);
    segments->setSizePolicy(
        loom::ui::SizePolicy::fixed(420.0f, 36.0f));
    auto compact_segments =
        std::make_shared<loom::ui::UISegmentedControl>();
    compact_segments->addSegment("Low");
    compact_segments->addSegment("Med");
    compact_segments->addSegment("High");
    compact_segments->addSegment("Max");
    compact_segments->setSelectedIndex(2);
    compact_segments->setSizePolicy(
        loom::ui::SizePolicy::fixed(420.0f, 36.0f));
    segment_row->addWidget(segments);
    segment_row->addWidget(compact_segments);
    segments_page->addWidget(segment_row);

    auto toast_page = makePage();
    toast_page->addWidget(
        makeLabel("Toasts: UIManager::showToast", 18));
    toast_page->addWidget(makeLabel(
        "Click a button; toasts stack, animate, and expire automatically.",
        15));
    auto toast_row = makeRow(12.0f, 40.0f);
    const auto makeToastButton = [&](const char* text,
                                     loom::ui::ToastType type) {
        auto button = std::make_shared<loom::ui::UITextButton>();
        button->setText(text);
        button->setCharacterSize(16);
        button->setSizePolicy(
            loom::ui::SizePolicy::fixed(208.0f, 40.0f));
        button->onClick().connect([&ui_manager, text, type] {
            loom::ui::ToastOptions options;
            options.type = type;
            options.duration = 2.5f;
            ui_manager.showToast(text, options);
        });
        return button;
    };
    toast_row->addWidget(
        makeToastButton("Info", loom::ui::ToastType::Info));
    toast_row->addWidget(
        makeToastButton("Success", loom::ui::ToastType::Success));
    toast_row->addWidget(
        makeToastButton("Warning", loom::ui::ToastType::Warning));
    toast_row->addWidget(
        makeToastButton("Error", loom::ui::ToastType::Error));
    toast_page->addWidget(toast_row);

    auto pictures_page = makePage();
    pictures_page->addWidget(
        makeLabel("Pictures: UIPicture", 18));
    auto pictures_row = makeRow(12.0f, 190.0f);
    const auto makePictureCell = [&](const char* key, const char* label) {
        auto cell = std::make_shared<loom::ui::UIVBox>(8.0f);
        cell->setDrawBackground(false);
        cell->setSizePolicy(
            loom::ui::SizePolicy::fixed(280.0f, 190.0f));
        auto picture = std::make_shared<loom::ui::UIPicture>();
        picture->setTexture(key);
        picture->setFitToSize(true);
        picture->setHoverEffect(false);
        picture->setSizePolicy(
            loom::ui::SizePolicy::fixed(280.0f, 150.0f));
        cell->addWidget(picture);
        cell->addWidget(makeLabel(label, 15));
        return cell;
    };
    pictures_row->addWidget(makePictureCell("image/forest", "Forest"));
    pictures_row->addWidget(makePictureCell("image/mountains", "Mountains"));
    pictures_row->addWidget(makePictureCell("image/wall", "Wall"));
    pictures_page->addWidget(pictures_row);

    auto rich_page = makePage();
    rich_page->addWidget(makeLabel("Rich text: UIRichLabel", 18));
    auto rich = std::make_shared<loom::ui::UIRichLabel>();
    rich->setCharacterSize(20);
    *rich << loom::ui::Color{214, 220, 232, 255} << "Health: "
          << loom::ui::Color{80, 220, 130, 255} << "85"
          << loom::ui::Color{214, 220, 232, 255} << " / 100";
    rich->setSizePolicy(
        loom::ui::SizePolicy::fixed(880.0f, 36.0f));
    rich_page->addWidget(rich);
    auto rich_hint = std::make_shared<loom::ui::UIRichLabel>();
    rich_hint->setCharacterSize(16);
    *rich_hint << loom::ui::Color{120, 180, 255, 255} << "Blue "
               << loom::ui::Color{255, 190, 90, 255} << "Orange "
               << loom::ui::Color{235, 120, 130, 255} << "Red";
    rich_hint->setSizePolicy(
        loom::ui::SizePolicy::fixed(880.0f, 30.0f));
    rich_page->addWidget(rich_hint);

    auto layout_page = makePage();
    layout_page->addWidget(makeLabel("Layout: UILine and UISpacer", 18));
    auto horizontal_line = std::make_shared<loom::ui::UILine>();
    horizontal_line->setOrientation(loom::ui::UILine::Horizontal);
    horizontal_line->setLineColor(loom::ui::Color{120, 180, 255, 255});
    horizontal_line->setLineThickness(2.0f);
    horizontal_line->setSizePolicy(
        loom::ui::SizePolicy::fixed(880.0f, 4.0f));
    layout_page->addWidget(horizontal_line);
    auto spacer_row = makeRow(0.0f, 40.0f);
    spacer_row->addWidget(makeLabel("Left", 16));
    auto spacer = std::make_shared<loom::ui::UISpacer>();
    spacer->setSizePolicy(loom::ui::SizePolicy::flex(1.0f, 1.0f));
    spacer_row->addWidget(spacer);
    spacer_row->addWidget(makeLabel("Right", 16));
    layout_page->addWidget(spacer_row);
    auto vertical_row = makeRow(14.0f, 80.0f);
    auto vertical_line = std::make_shared<loom::ui::UILine>();
    vertical_line->setOrientation(loom::ui::UILine::Vertical);
    vertical_line->setLineColor(loom::ui::Color{255, 190, 90, 255});
    vertical_line->setLineThickness(2.0f);
    vertical_line->setSizePolicy(
        loom::ui::SizePolicy::fixed(4.0f, 80.0f));
    vertical_row->addWidget(vertical_line);
    vertical_row->addWidget(makeLabel("Vertical rule", 16));
    layout_page->addWidget(vertical_row);

    auto stress_page = makePage();
    stress_page->addWidget(
        makeLabel("Layout stress: wrap, overflow, nested flex", 18));
    auto stress_row = makeRow(16.0f, 300.0f);

    auto wrap_panel = std::make_shared<loom::ui::UIPanel>();
    wrap_panel->setTitle("Wrap");
    wrap_panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 300.0f));
    auto wrap_label = std::make_shared<loom::ui::UILabel>();
    wrap_label->setText(
        "This narrow panel contains a long paragraph. It should wrap at "
        "the available width without escaping the panel or overlapping "
        "the next widget.");
    wrap_label->setCharacterSize(15);
    wrap_panel->setContent(wrap_label);

    auto overflow_panel = std::make_shared<loom::ui::UIPanel>();
    overflow_panel->setTitle("Overflow");
    overflow_panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 300.0f));
    auto overflow_list = std::make_shared<loom::ui::UIListWidget>();
    std::vector<loom::ui::String> many_items;
    for (int item = 1; item <= 24; ++item) {
        char text[16];
        std::snprintf(text, sizeof(text), "Item %02d", item);
        many_items.emplace_back(text);
    }
    overflow_list->setItems(many_items);
    overflow_panel->setContent(overflow_list);

    auto nested_panel = std::make_shared<loom::ui::UIPanel>();
    nested_panel->setTitle("Nested");
    nested_panel->setSizePolicy(
        loom::ui::SizePolicy::fixed(280.0f, 300.0f));
    auto nested = std::make_shared<loom::ui::UIVBox>(8.0f);
    nested->setDrawBackground(false);
    nested->addWidget(makeLabel("Fixed row", 15));
    auto fixed_row = std::make_shared<loom::ui::UIHBox>(8.0f);
    fixed_row->setDrawBackground(false);
    fixed_row->setSizePolicy(
        loom::ui::SizePolicy::fixed(240.0f, 36.0f));
    for (int i = 0; i < 3; ++i) {
        auto button = std::make_shared<loom::ui::UITextButton>();
        button->setText("Fixed");
        button->setCharacterSize(13);
        button->setSizePolicy(
            loom::ui::SizePolicy::fixed(72.0f, 36.0f));
        fixed_row->addWidget(button);
    }
    nested->addWidget(fixed_row);
    nested->addWidget(makeLabel("Flex row", 15));
    auto flex_row = std::make_shared<loom::ui::UIHBox>(8.0f);
    flex_row->setDrawBackground(false);
    flex_row->setSizePolicy(
        loom::ui::SizePolicy::fixed(240.0f, 36.0f));
    auto left_fixed = std::make_shared<loom::ui::UITextButton>();
    left_fixed->setText("Left");
    left_fixed->setCharacterSize(13);
    left_fixed->setSizePolicy(
        loom::ui::SizePolicy::fixed(64.0f, 36.0f));
    auto right_fixed = std::make_shared<loom::ui::UITextButton>();
    right_fixed->setText("Right");
    right_fixed->setCharacterSize(13);
    right_fixed->setSizePolicy(
        loom::ui::SizePolicy::fixed(64.0f, 36.0f));
    auto flex_spacer = std::make_shared<loom::ui::UISpacer>();
    flex_spacer->setSizePolicy(loom::ui::SizePolicy::flex(1.0f, 1.0f));
    flex_row->addWidget(left_fixed);
    flex_row->addWidget(flex_spacer);
    flex_row->addWidget(right_fixed);
    nested->addWidget(flex_row);
    nested_panel->setContent(nested);

    stress_row->addWidget(wrap_panel);
    stress_row->addWidget(overflow_panel);
    stress_row->addWidget(nested_panel);
    stress_page->addWidget(stress_row);

    auto tabs = std::make_shared<loom::ui::UITabWidget>();
    tabs->setPosition({20.0f, 20.0f});
    tabs->setSize({920.0f, 500.0f});
    tabs->addTab("Buttons", buttons_page);
    tabs->addTab("Text", text_page);
    tabs->addTab("Toggles", toggles_page);
    tabs->addTab("Sliders", sliders_page);
    tabs->addTab("Data", collections_page);
    tabs->addTab("Panels", panels_page);
    tabs->addTab("Segment", segments_page);
    tabs->addTab("Toast", toast_page);
    tabs->addTab("Pictures", pictures_page);
    tabs->addTab("Rich", rich_page);
    tabs->addTab("Layout", layout_page);
    tabs->addTab("Stress", stress_page);
    ui_manager.addWidget(tabs);
    tabs->relayout();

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
                ui.fillRect(
                    {{0.0f, 0.0f},
                     {static_cast<float>(width), static_cast<float>(height)}},
                    loom::ui::Color{24, 28, 36, 255});
                ui_manager.draw(ui);
                ui.end(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [](const loom::FrameContext&) { return true; });
}
