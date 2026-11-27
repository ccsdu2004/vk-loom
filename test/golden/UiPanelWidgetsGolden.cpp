#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UIComboBox.h>
#include <loom_ext/ui/widgets/UILabel.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIPanel.h>
#include <loom_ext/ui/widgets/UITabWidget.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

#ifndef LOOM_UI_PANEL_WIDGETS_GOLDEN_FONT_PATH
#define LOOM_UI_PANEL_WIDGETS_GOLDEN_FONT_PATH "arial.ttf"
#endif

int runPanelWidgetsScene(int frames, uint32_t size, const std::string& output) {
    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions options;
    options.sizes = {14};
    options.sample_text = "PanelBodyLowHighOneTwo";
    auto loaded = loom::text::FontAtlas::load(
        LOOM_UI_PANEL_WIDGETS_GOLDEN_FONT_PATH, options);
    if (!loaded) {
        std::fprintf(stderr, "FontAtlas::load failed: %s\n",
                     loaded.error().message.c_str());
        return 1;
    }
    atlas = std::move(*loaded);

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    loom::ui::UiText text(renderer, atlas);
    if (!text.valid()) {
        std::fprintf(stderr, "UiText initialization failed\n");
        return 1;
    }

    loom::ui::UiRenderTarget ui(renderer,
                                LOOM_UI_PANEL_WIDGETS_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);

    auto body = std::make_shared<loom::ui::UILabel>();
    body->setText("Body");
    body->setCharacterSize(14);
    auto panel = std::make_shared<loom::ui::UIPanel>();
    panel->setPosition({8.0f, 8.0f});
    panel->setSize({88.0f, 80.0f});
    panel->setTitle("Panel");
    panel->setContent(body);

    auto combo = std::make_shared<loom::ui::UIComboBox>();
    combo->setPosition({8.0f, 100.0f});
    combo->setSize({88.0f, 28.0f});
    combo->setItems({"Low", "High"});
    combo->setSelectedIndex(1);

    auto tabs = std::make_shared<loom::ui::UITabWidget>();
    tabs->setPosition({108.0f, 8.0f});
    tabs->setSize({84.0f, 140.0f});
    tabs->addTab("One", std::make_shared<loom::ui::UIWidget>());
    tabs->addTab("Two", std::make_shared<loom::ui::UIWidget>());

    manager.addWidget(panel);
    manager.addWidget(combo);
    manager.addWidget(tabs);
    tabs->relayout();

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_panel_widgets_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = size,
                              .height = size});
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                ui.begin(size, size);
                ui.fillRect(
                    {{0.0f, 0.0f}, {static_cast<float>(size),
                                   static_cast<float>(size)}},
                    loom::ui::Color{24, 28, 36, 255});
                manager.draw(ui);
                ui.end(command_buffer);
            });
    });

    const int render_count = frames > 0 ? frames : 1;
    for (int frame = 0; frame < render_count; ++frame) {
        renderer.beginFrame();
        renderer.endFrame();
    }
    loom::detail::rendererWaitIdle(renderer);

    if (!output.empty()) {
        if (auto saved = renderer.saveTexture(offscreen, output); !saved) {
            std::fprintf(stderr, "saveTexture failed: %s\n",
                         saved.error().message.c_str());
            return 1;
        }
    }
    std::printf("ui_panel_widgets_golden: rendered %ux%u scene\n", size, size);
    return 0;
}
