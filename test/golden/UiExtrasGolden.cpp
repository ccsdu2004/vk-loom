#include <loom/Loom.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/Ui.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>

#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_UI_EXTRAS_GOLDEN_FONT_PATH
#define LOOM_UI_EXTRAS_GOLDEN_FONT_PATH "arial.ttf"
#endif
#ifndef LOOM_UI_EXTRAS_GOLDEN_SHADER_DIR
#define LOOM_UI_EXTRAS_GOLDEN_SHADER_DIR "."
#endif

namespace {

using Setup = std::function<void(loom::Renderer&, loom::ui::UiRenderTarget&,
                                 loom::ui::UIManager&,
                                 std::vector<loom::TextureOwner>&)>;

int runUiScene(uint32_t size, const std::string& output, const char* name,
               const Setup& setup) {
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {13, 14, 15, 16, 18, 20};
    atlas_options.sample_text =
        "Buttons Text Toggle Slider Segment Toast Pictures Rich Layout "
        "Item 01 Health 85 / 100 Left Right Fixed Flex";
    auto atlas_result = loom::text::FontAtlas::load(
        LOOM_UI_EXTRAS_GOLDEN_FONT_PATH, atlas_options);
    if (!atlas_result) {
        std::fprintf(stderr, "FontAtlas::load failed: %s\n",
                     atlas_result.error().message.c_str());
        return 1;
    }
    loom::text::FontAtlas atlas = std::move(*atlas_result);

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    loom::ui::UiText ui_text(renderer, atlas);
    if (!ui_text.valid()) {
        std::fprintf(stderr, "UiText initialization failed\n");
        return 1;
    }
    loom::ui::UiRenderTarget ui(renderer, LOOM_UI_EXTRAS_GOLDEN_SHADER_DIR);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }
    loom::ui::UIManager manager;
    manager.setTextRenderer(&ui_text);
    manager.setResourceRegistry(&ui.textures());

    std::vector<loom::TextureOwner> textures;
    setup(renderer, ui, manager, textures);
    manager.update(0.0f);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            std::string(name) + "_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = size,
                              .height = size});
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback([&](loom::CommandBuffer& cb,
                                const loom::FrameParams&) {
            ui.begin(size, size);
            ui.fillRect({{0.0f, 0.0f},
                         {static_cast<float>(size),
                          static_cast<float>(size)}},
                        loom::ui::Color{24, 28, 36, 255});
            manager.draw(ui);
            ui.end(cb);
        });
    });
    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    if (!output.empty()) {
        if (auto saved = renderer.saveTexture(offscreen, output); !saved) {
            std::fprintf(stderr, "saveTexture failed: %s\n",
                         saved.error().message.c_str());
            return 1;
        }
    }
    std::printf("%s: rendered %ux%u scene\n", name, size, size);
    return 0;
}

}  // namespace

int runSegmentScene(int frames, uint32_t size, const std::string& output) {
    (void)frames;
    return runUiScene(size, output, "ui_segment_golden",
                      [](auto&, auto&, auto& manager, auto&) {
        auto first = std::make_shared<loom::ui::UISegmentedControl>();
        first->addSegment("One");
        first->addSegment("Two");
        first->addSegment("Three");
        first->setSelectedIndex(1);
        first->setPosition({16.0f, 24.0f});
        first->setSize({128.0f, 30.0f});
        manager.addWidget(first);

        auto second = std::make_shared<loom::ui::UISegmentedControl>();
        second->addSegment("Low");
        second->addSegment("Med");
        second->addSegment("High");
        second->setSelectedIndex(2);
        second->setPosition({16.0f, 68.0f});
        second->setSize({128.0f, 30.0f});
        manager.addWidget(second);

        auto disabled = std::make_shared<loom::ui::UISegmentedControl>();
        disabled->addSegment("A");
        disabled->addSegment("B");
        disabled->addSegment("C");
        disabled->setPosition({16.0f, 112.0f});
        disabled->setSize({128.0f, 30.0f});
        disabled->setEnabled(false);
        manager.addWidget(disabled);
    });
}

int runToastScene(int frames, uint32_t size, const std::string& output) {
    (void)frames;
    return runUiScene(size, output, "ui_toast_golden",
                      [](auto&, auto&, auto& manager, auto&) {
        const loom::ui::ToastType types[] = {
            loom::ui::ToastType::Info, loom::ui::ToastType::Success,
            loom::ui::ToastType::Warning, loom::ui::ToastType::Error};
        const char* labels[] = {"Info", "Success", "Warning", "Error"};
        for (int i = 0; i < 4; ++i) {
            auto toast = std::make_shared<loom::ui::UIToast>();
            loom::ui::ToastOptions options;
            options.type = types[i];
            options.animation = loom::ui::ToastAnimation::Fade;
            options.duration = 10.0f;
            toast->configure(labels[i], options);
            toast->setPosition({16.0f, 16.0f + i * 34.0f});
            toast->setSize({128.0f, 28.0f});
            toast->start();
            toast->update(0.5f);
            manager.addWidget(toast);
        }
    });
}

int runPicturesScene(int frames, uint32_t size, const std::string& output) {
    (void)frames;
    return runUiScene(size, output, "ui_pictures_golden",
                      [](auto& renderer, auto& ui, auto& manager,
                         auto& textures) {
        const auto add_texture = [&](const char* key, std::uint8_t r,
                                     std::uint8_t g, std::uint8_t b,
                                     uint32_t w, uint32_t h) {
            std::vector<std::byte> pixels(w * h * 4);
            for (uint32_t i = 0; i < w * h; ++i) {
                pixels[i * 4 + 0] = static_cast<std::byte>(r);
                pixels[i * 4 + 1] = static_cast<std::byte>(g);
                pixels[i * 4 + 2] = static_cast<std::byte>(b);
                pixels[i * 4 + 3] = std::byte{0xFF};
            }
            auto created = renderer.createTexture(
                loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                                  .width = w,
                                  .height = h},
                std::span<const std::byte>(pixels));
            if (!created) {
                return loom::TextureHandle{};
            }
            textures.push_back(std::move(*created));
            auto view = textures.back().view();
            ui.textures().registerTexture(
                key, view, {static_cast<float>(w), static_cast<float>(h)});
            return view;
        };
        add_texture("pic/red", 210, 90, 90, 32, 32);
        add_texture("pic/green", 90, 190, 120, 32, 16);
        add_texture("pic/blue", 90, 140, 230, 16, 32);
        const char* keys[] = {"pic/red", "pic/green", "pic/blue"};
        for (int i = 0; i < 3; ++i) {
            auto picture = std::make_shared<loom::ui::UIPicture>();
            picture->setTexture(keys[i]);
            picture->setFitToSize(true);
            picture->setHoverEffect(false);
            picture->setPosition({16.0f + i * 44.0f, 24.0f});
            picture->setSize({36.0f, 80.0f});
            manager.addWidget(picture);
        }
    });
}

int runRichScene(int frames, uint32_t size, const std::string& output) {
    (void)frames;
    return runUiScene(size, output, "ui_rich_golden",
                      [](auto&, auto&, auto& manager, auto&) {
        auto rich = std::make_shared<loom::ui::UIRichLabel>();
        rich->setCharacterSize(20);
        *rich << loom::ui::Color{214, 220, 232, 255} << "Health: "
              << loom::ui::Color{80, 220, 130, 255} << "85"
              << loom::ui::Color{214, 220, 232, 255} << " / 100";
        rich->setPosition({16.0f, 40.0f});
        rich->setSize({128.0f, 28.0f});
        manager.addWidget(rich);

        auto second = std::make_shared<loom::ui::UIRichLabel>();
        second->setCharacterSize(16);
        *second << loom::ui::Color{120, 180, 255, 255} << "Blue "
                << loom::ui::Color{255, 190, 90, 255} << "Orange "
                << loom::ui::Color{235, 120, 130, 255} << "Red";
        second->setPosition({16.0f, 84.0f});
        second->setSize({128.0f, 24.0f});
        manager.addWidget(second);
    });
}

int runLayoutScene(int frames, uint32_t size, const std::string& output) {
    (void)frames;
    return runUiScene(size, output, "ui_layout_golden",
                      [](auto&, auto&, auto& manager, auto&) {
        auto horizontal = std::make_shared<loom::ui::UILine>();
        horizontal->setOrientation(loom::ui::UILine::Horizontal);
        horizontal->setLineColor(loom::ui::Color{120, 180, 255, 255});
        horizontal->setLineThickness(2.0f);
        horizontal->setPosition({16.0f, 36.0f});
        horizontal->setSize({128.0f, 4.0f});
        manager.addWidget(horizontal);

        auto left = std::make_shared<loom::ui::UILabel>();
        left->setText("Left");
        left->setCharacterSize(16);
        left->setPosition({16.0f, 56.0f});
        manager.addWidget(left);
        auto right = std::make_shared<loom::ui::UILabel>();
        right->setText("Right");
        right->setCharacterSize(16);
        right->setPosition({112.0f, 56.0f});
        manager.addWidget(right);

        auto vertical = std::make_shared<loom::ui::UILine>();
        vertical->setOrientation(loom::ui::UILine::Vertical);
        vertical->setLineColor(loom::ui::Color{255, 190, 90, 255});
        vertical->setLineThickness(2.0f);
        vertical->setPosition({32.0f, 88.0f});
        vertical->setSize({4.0f, 48.0f});
        manager.addWidget(vertical);
    });
}

int runStressScene(int frames, uint32_t size, const std::string& output) {
    (void)frames;
    return runUiScene(size, output, "ui_stress_golden",
                      [](auto&, auto&, auto& manager, auto&) {
        auto wrap_panel = std::make_shared<loom::ui::UIPanel>();
        wrap_panel->setTitle("Wrap");
        wrap_panel->setPosition({8.0f, 8.0f});
        wrap_panel->setSize({88.0f, 150.0f});
        auto wrap = std::make_shared<loom::ui::UILabel>();
        wrap->setText("Long text wraps inside a narrow panel.");
        wrap->setCharacterSize(13);
        wrap_panel->setContent(wrap);
        manager.addWidget(wrap_panel);

        auto list_panel = std::make_shared<loom::ui::UIPanel>();
        list_panel->setTitle("Overflow");
        list_panel->setPosition({104.0f, 8.0f});
        list_panel->setSize({88.0f, 150.0f});
        auto list = std::make_shared<loom::ui::UIListWidget>();
        list->setItems({"01", "02", "03", "04", "05", "06",
                        "07", "08", "09", "10", "11", "12"});
        list_panel->setContent(list);
        manager.addWidget(list_panel);
    });
}
