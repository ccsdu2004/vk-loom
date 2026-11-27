#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UiTheme.h>
#include <loom_ext/ui/widgets/UILabel.h>
#include <loom_ext/ui/widgets/UILineEdit.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIPanel.h>
#include <loom_ext/ui/widgets/UITextButton.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_UI_THEME_GOLDEN_FONT_PATH
#define LOOM_UI_THEME_GOLDEN_FONT_PATH "arial.ttf"
#endif
#ifndef LOOM_UI_THEME_GOLDEN_DATA_DIR
#define LOOM_UI_THEME_GOLDEN_DATA_DIR ""
#endif

int runThemeScene(int frames, uint32_t size, const std::string& output) {
    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions options;
    options.sizes = {14};
    options.sample_text = "ButtonEditPanelBody";
    auto loaded = loom::text::FontAtlas::load(
        LOOM_UI_THEME_GOLDEN_FONT_PATH, options);
    if (!loaded) {
        return 1;
    }
    atlas = std::move(*loaded);

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    loom::ui::UiText text(renderer, atlas);
    loom::ui::UiRenderTarget ui(renderer, LOOM_UI_THEME_GOLDEN_SHADER_DIR);
    if (!text.valid() || !ui.valid()) {
        return 1;
    }

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);
    manager.setResourceRegistry(&ui.textures());

    std::vector<loom::TextureOwner> owners;
    const auto loadGrey = [&](const char* name) {
        const std::string path =
            std::string(LOOM_UI_THEME_GOLDEN_DATA_DIR) + "/ui/grey-ui/" +
            name + ".png";
        auto image = loom::importTexture(path);
        if (!image) {
            return;
        }
        auto created = renderer.createTexture(
            image->desc, std::span<const std::byte>(image->pixels));
        if (!created) {
            return;
        }
        owners.push_back(std::move(*created));
        ui.textures().registerTexture(
            std::string("grey/") + name, owners.back().view(),
            {static_cast<float>(image->desc.width),
             static_cast<float>(image->desc.height)});
    };
    for (const char* name : {"button_rectangle_depth_flat",
                             "button_rectangle_depth_gloss",
                             "button_rectangle_depth_border",
                             "button_rectangle_flat"}) {
        loadGrey(name);
    }

    loom::ui::UiTheme theme;
    std::string error;
    if (!theme.loadFile(std::string(LOOM_UI_THEME_GOLDEN_DATA_DIR) +
                            "/ui/grey-ui/theme.xml",
                        error)) {
        std::fprintf(stderr, "theme load failed: %s\n", error.c_str());
        return 1;
    }
    theme.apply(manager);

    auto button = std::make_shared<loom::ui::UITextButton>();
    button->setText("Button");
    button->setCharacterSize(14);
    button->setPosition({16.0f, 16.0f});
    button->setSize({96.0f, 32.0f});

    auto edit = std::make_shared<loom::ui::UILineEdit>();
    edit->setText("Edit");
    edit->setCharacterSize(14);
    edit->setPosition({16.0f, 56.0f});
    edit->setSize({96.0f, 30.0f});

    auto body = std::make_shared<loom::ui::UILabel>();
    body->setText("Body");
    body->setCharacterSize(14);
    auto panel = std::make_shared<loom::ui::UIPanel>();
    panel->setPosition({16.0f, 96.0f});
    panel->setSize({96.0f, 72.0f});
    panel->setTitle("Panel");
    panel->setContent(body);

    manager.addWidget(button);
    manager.addWidget(edit);
    manager.addWidget(panel);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_theme_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = size,
                              .height = size});
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback([&](loom::CommandBuffer& cb, const loom::FrameParams&) {
            ui.begin(size, size);
            ui.fillRect({{0.0f, 0.0f},
                         {static_cast<float>(size), static_cast<float>(size)}},
                        loom::ui::Color{24, 28, 36, 255});
            manager.draw(ui);
            ui.end(cb);
        });
    });

    for (int frame = 0; frame < (frames > 0 ? frames : 1); ++frame) {
        renderer.beginFrame();
        renderer.endFrame();
    }
    loom::detail::rendererWaitIdle(renderer);
    if (!output.empty()) {
        auto saved = renderer.saveTexture(offscreen, output);
        if (!saved) {
            return 1;
        }
    }
    return 0;
}
