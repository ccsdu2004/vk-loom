#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiResourceRegistry.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/style/UIButtonStyle.h>
#include <loom_ext/ui/widgets/UIImageButton.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <CLI/CLI.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_UI_IMAGE_BUTTON_GOLDEN_FONT_PATH
#define LOOM_UI_IMAGE_BUTTON_GOLDEN_FONT_PATH "arial.ttf"
#endif

namespace {

class GoldenImageButton : public loom::ui::UIImageButton {
public:
    using UIImageButton::UIImageButton;
    void forceState(loom::ui::UIWidget::State state) { setState(state); }
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 1;
    uint32_t size = 128;
    std::string output;
    CLI::App app{"Loom UIImageButton golden scene"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Square render size");
    app.add_option("--output", output, "PPM output path");
    CLI11_PARSE(app, argc, argv);

    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {11};
    atlas_options.sample_text = "Open";
    auto atlas_result =
        loom::text::FontAtlas::load(LOOM_UI_IMAGE_BUTTON_GOLDEN_FONT_PATH,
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

    std::array<std::byte, 8 * 8 * 4> pixels{};
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * 8 + x) * 4;
            const bool right = x >= 4;
            const bool bottom = y >= 4;
            pixels[index + 0] =
                std::byte{static_cast<unsigned char>(right ? 0xE8 : 0x36)};
            pixels[index + 1] =
                std::byte{static_cast<unsigned char>(bottom ? 0x8C : 0xD8)};
            pixels[index + 2] =
                std::byte{static_cast<unsigned char>(right ? 0x4A : 0xB0)};
            pixels[index + 3] = std::byte{0xFF};
        }
    }
    auto icon = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 8,
                          .height = 8},
        std::span<const std::byte>(pixels));
    if (!icon) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     icon.error().message.c_str());
        return 1;
    }

    loom::ui::UiText text(renderer, atlas);
    if (!text.valid()) {
        std::fprintf(stderr, "UiText initialization failed\n");
        return 1;
    }

    loom::ui::UiResourceRegistry registry;
    registry.registerTexture("test/icon", icon->view(), {8.0f, 8.0f});

    loom::ui::UiRenderTarget ui(renderer,
                                LOOM_UI_IMAGE_BUTTON_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);
    manager.setResourceRegistry(&registry);

    loom::ui::UIButtonStyle style(loom::ui::WidgetType::ImageButton);
    style.normal = loom::ui::Color{70, 90, 130, 255};
    style.hover = loom::ui::Color{80, 140, 210, 255};
    style.pressed = loom::ui::Color{40, 60, 90, 255};
    style.normalText = loom::ui::Color::White;
    style.hoverText = loom::ui::Color::White;
    style.pressedText = loom::ui::Color::White;

    auto normal = std::make_shared<GoldenImageButton>();
    normal->setIcon("test/icon");
    normal->setPosition({16.0f, 40.0f});
    normal->setSize({48.0f, 48.0f});
    normal->setStyle(&style);
    normal->setColorTransition(false);

    auto hover = std::make_shared<GoldenImageButton>();
    hover->setIcon("test/icon");
    hover->setText("Open");
    hover->setCharacterSize(11);
    hover->setPosition({64.0f, 40.0f});
    hover->setSize({48.0f, 48.0f});
    hover->setStyle(&style);
    hover->setColorTransition(false);
    hover->forceState(loom::ui::UIWidget::State::Hover);

    manager.addWidget(normal);
    manager.addWidget(hover);
    manager.update(1.0f / 60.0f);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_image_button_color",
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
    std::printf("ui_image_button_golden: rendered %ux%u scene\n", size, size);
    return 0;
}
