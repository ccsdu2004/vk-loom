#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UIListWidget.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UITableWidget.h>
#include <loom_ext/ui/widgets/UITreeWidget.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_UI_COLLECTIONS_GOLDEN_FONT_PATH
#define LOOM_UI_COLLECTIONS_GOLDEN_FONT_PATH "arial.ttf"
#endif

int runCollectionsScene(int frames, uint32_t size, const std::string& output) {
    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {12, 13};
    atlas_options.sample_text = "ABC123NameStateRootChildItem";
    auto atlas_result =
        loom::text::FontAtlas::load(LOOM_UI_COLLECTIONS_GOLDEN_FONT_PATH,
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
                                LOOM_UI_COLLECTIONS_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::ui::UIManager manager;
    manager.setTextRenderer(&text);

    auto list = std::make_shared<loom::ui::UIListWidget>();
    list->setPosition({4.0f, 4.0f});
    list->setSize({40.0f, 120.0f});
    list->setItems({"A", "B", "C", "D"});

    auto table = std::make_shared<loom::ui::UITableWidget>();
    table->setPosition({46.0f, 4.0f});
    table->setSize({60.0f, 120.0f});
    table->setColumnCount(2);
    table->setColumnWidth(0, 30.0f);
    table->setColumnWidth(1, 22.0f);
    table->setHeader({"N", "S"});
    table->addRow({"1", "A"});
    table->addRow({"2", "B"});
    table->addRow({"3", "C"});

    auto tree = std::make_shared<loom::ui::UITreeWidget>();
    tree->setPosition({108.0f, 4.0f});
    tree->setSize({52.0f, 120.0f});
    auto* root = tree->root();
    auto* a = tree->addNode(root, "Root");
    tree->addNode(a, "A");
    tree->addNode(a, "B");
    tree->setSelected(a);

    manager.addWidget(list);
    manager.addWidget(table);
    manager.addWidget(tree);
    list->update(0.0f);
    table->update(0.0f);
    tree->update(0.0f);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "ui_collections_color",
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
    std::printf("ui_collections_golden: rendered %ux%u scene\n", size, size);
    return 0;
}
