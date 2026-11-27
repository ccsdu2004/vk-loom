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
        .title = "Loom: UI List + Table + Tree",
        .width = 640,
        .height = 360,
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

    auto list = std::make_shared<loom::ui::UIListWidget>();
    list->setItems({"Alpha", "Beta", "Gamma", "Delta"});
    list->setSize({180.0f, 260.0f});
    auto list_panel = std::make_shared<loom::ui::UIPanel>();
    list_panel->setPosition({30.0f, 40.0f});
    list_panel->setSize({200.0f, 300.0f});
    list_panel->setTitle("List");
    list_panel->setContent(list);

    auto table = std::make_shared<loom::ui::UITableWidget>();
    table->setColumnCount(2);
    table->setColumnWidth(0, 90.0f);
    table->setColumnWidth(1, 70.0f);
    table->setHeader({"Name", "Value"});
    table->addRow({"One", "10"});
    table->addRow({"Two", "20"});
    table->addRow({"Three", "30"});
    table->setSize({180.0f, 260.0f});
    auto table_panel = std::make_shared<loom::ui::UIPanel>();
    table_panel->setPosition({240.0f, 40.0f});
    table_panel->setSize({200.0f, 300.0f});
    table_panel->setTitle("Table");
    table_panel->setContent(table);

    auto tree = std::make_shared<loom::ui::UITreeWidget>();
    auto* root = tree->root();
    auto* scene = tree->addNode(root, "Scene");
    tree->addNode(scene, "Terrain");
    auto* units = tree->addNode(scene, "Units");
    tree->addNode(units, "Infantry");
    tree->addNode(units, "Cavalry");
    tree->setSelected(units);
    tree->setSize({180.0f, 260.0f});
    auto tree_panel = std::make_shared<loom::ui::UIPanel>();
    tree_panel->setPosition({450.0f, 40.0f});
    tree_panel->setSize({200.0f, 300.0f});
    tree_panel->setTitle("Tree");
    tree_panel->setContent(tree);

    ui_manager.addWidget(list_panel);
    ui_manager.addWidget(table_panel);
    ui_manager.addWidget(tree_panel);
    list_panel->relayout();
    table_panel->relayout();
    tree_panel->relayout();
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
