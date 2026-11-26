#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UILabel.h>
#include <loom_ext/ui/widgets/UIManager.h>

#include <CLI/CLI.hpp>

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

#ifndef LOOM_UI_LABEL_GOLDEN_FONT_PATH
#define LOOM_UI_LABEL_GOLDEN_FONT_PATH "arial.ttf"
#endif

namespace {

std::shared_ptr<loom::ui::UILabel> makeLabel(
    const char* text, float y, loom::ui::HAnchor align,
    loom::ui::Color color = loom::ui::Color::White) {
    auto label = std::make_shared<loom::ui::UILabel>();
    label->setText(text);
    label->setCharacterSize(14);
    label->setPosition({4.0f, y});
    label->setSize({120.0f, 24.0f});
    label->setAlignment(align);
    label->setTextColor(color);
    return label;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 1;
    uint32_t size = 128;
    std::string output;
    CLI::App app{"Loom UILabel golden scene"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Square render size");
    app.add_option("--output", output, "PPM output path");
    CLI11_PARSE(app, argc, argv);

    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {14};
    atlas_options.sample_text = "Left Center Right Wrapped label text";
    auto atlas_result =
        loom::text::FontAtlas::load(LOOM_UI_LABEL_GOLDEN_FONT_PATH,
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

    loom::ui::UiRenderTarget ui(renderer, LOOM_UI_LABEL_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);
    manager.addWidget(makeLabel("Left", 8.0f, loom::ui::HAnchor::Left));
    manager.addWidget(makeLabel("Center", 40.0f, loom::ui::HAnchor::HCenter));
    manager.addWidget(makeLabel("Right", 72.0f, loom::ui::HAnchor::Right));
    auto wrapped = makeLabel("Wrapped label text", 100.0f,
                             loom::ui::HAnchor::Left);
    wrapped->setWrapEnabled(true);
    wrapped->setSize({120.0f, 28.0f});
    manager.addWidget(wrapped);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_label_color",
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
    std::printf("ui_label_golden: rendered %ux%u label scene\n", size, size);
    return 0;
}
