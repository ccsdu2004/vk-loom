#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIProgressBar.h>
#include <loom_ext/ui/widgets/UISlider.h>


#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

#ifndef LOOM_UI_SLIDER_PROGRESS_GOLDEN_FONT_PATH
#define LOOM_UI_SLIDER_PROGRESS_GOLDEN_FONT_PATH "arial.ttf"
#endif

int runSliderProgressScene(int frames, uint32_t size, const std::string& output) {

    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {14};
    atlas_options.sample_text = "62%";
    auto atlas_result =
        loom::text::FontAtlas::load(LOOM_UI_SLIDER_PROGRESS_GOLDEN_FONT_PATH,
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

    loom::ui::UiRenderTarget ui(renderer,
                                LOOM_UI_SLIDER_PROGRESS_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);

    auto horizontal = std::make_shared<loom::ui::UISlider>();
    horizontal->setPosition({16.0f, 12.0f});
    horizontal->setSize({96.0f, 24.0f});
    horizontal->setRange(0.0f, 100.0f);
    horizontal->setValue(35.0f);

    auto progress = std::make_shared<loom::ui::UIProgressBar>();
    progress->setPosition({16.0f, 52.0f});
    progress->setSize({96.0f, 16.0f});
    progress->setRange(0.0f, 100.0f);
    progress->setValue(62.0f);
    progress->setShowText(true);

    auto vertical = std::make_shared<loom::ui::UISlider>();
    vertical->setOrientation(loom::ui::UISlider::Orientation::Vertical);
    vertical->setPosition({16.0f, 80.0f});
    vertical->setSize({24.0f, 40.0f});
    vertical->setRange(0.0f, 100.0f);
    vertical->setValue(70.0f);

    manager.addWidget(horizontal);
    manager.addWidget(progress);
    manager.addWidget(vertical);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_slider_progress_color",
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
    std::printf("ui_slider_progress_golden: rendered %ux%u scene\n", size, size);
    return 0;
}
