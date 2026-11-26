#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UITextButton.h>

#include <CLI/CLI.hpp>

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

#ifndef LOOM_UI_BUTTON_GOLDEN_FONT_PATH
#define LOOM_UI_BUTTON_GOLDEN_FONT_PATH "arial.ttf"
#endif

namespace {

class GoldenButton : public loom::ui::UITextButton {
public:
    using UITextButton::UITextButton;
    void forceState(loom::ui::UIWidget::State state) { setState(state); }
};

std::shared_ptr<GoldenButton> makeButton(
    const char* text, float y, const loom::ui::UIButtonStyle& style) {
    auto button = std::make_shared<GoldenButton>();
    button->setText(text);
    button->setCharacterSize(14);
    button->setPosition({8.0f, y});
    button->setSize({112.0f, 32.0f});
    button->setStyle(&style);
    button->setColorTransition(false);
    return button;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 1;
    uint32_t size = 128;
    std::string output;
    CLI::App app{"Loom UIButton golden scene"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Square render size");
    app.add_option("--output", output, "PPM output path");
    CLI11_PARSE(app, argc, argv);

    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {14};
    atlas_options.sample_text = "Normal Hover Pressed";
    auto atlas_result =
        loom::text::FontAtlas::load(LOOM_UI_BUTTON_GOLDEN_FONT_PATH,
                                    atlas_options);
    if (!atlas_result) {
        std::fprintf(stderr, "FontAtlas::load failed: %s\n",
                     atlas_result.error().message.c_str());
        return 1;
    }
    atlas = std::move(*atlas_result);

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

    loom::ui::UiRenderTarget ui(renderer, LOOM_UI_BUTTON_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::ui::UIButtonStyle style(loom::ui::WidgetType::Button);
    style.normal = loom::ui::Color{70, 90, 130, 255};
    style.hover = loom::ui::Color{80, 140, 210, 255};
    style.pressed = loom::ui::Color{40, 60, 90, 255};
    style.normalText = loom::ui::Color::White;
    style.hoverText = loom::ui::Color::White;
    style.pressedText = loom::ui::Color::White;

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);
    auto normal = makeButton("Normal", 8.0f, style);
    auto hover = makeButton("Hover", 48.0f, style);
    auto pressed = makeButton("Pressed", 88.0f, style);
    manager.addWidget(normal);
    manager.addWidget(hover);
    manager.addWidget(pressed);

    hover->forceState(loom::ui::UIWidget::State::Hover);
    pressed->forceState(loom::ui::UIWidget::State::Pressed);
    manager.update(1.0f / 60.0f);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_button_color",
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
    std::printf("ui_button_golden: rendered %ux%u button scene\n", size, size);
    return 0;
}
