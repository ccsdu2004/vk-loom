#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>
#include <loom_ext/ui/widgets/UILabel.h>
#include <loom_ext/ui/widgets/UIManager.h>
#include <loom_ext/ui/widgets/UIPicture.h>

#include <memory>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/glm.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    CLI::App app{"Loom ui_overlay sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    CLI11_PARSE(app, argc, argv);

    loom::text::FontAtlas atlas;
    std::string error;
    const std::vector<int> sizes = {18, 20, 22, 40};
    if (!atlas.load(font_path, std::span<const int>(sizes),
                    "UI Overlay Panel Forest Mountains Swords "
                    "2D panel image quads FreeType text "
                    "share one UI pass.",
                    error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: UI Overlay",
        .width = 1280,
        .height = 720,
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

    const auto load_texture = [&](const std::string& path) {
        using LoadedTexture = std::pair<loom::TextureOwner, glm::vec2>;
        auto imported = loom::importTexture(path);
        if (!imported) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         imported.error().message.c_str());
            return LoadedTexture{};
        }
        const glm::vec2 size{static_cast<float>(imported->desc.width),
                             static_cast<float>(imported->desc.height)};
        auto texture = renderer.createTexture(
            imported->desc, std::span<const std::byte>(imported->pixels));
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return LoadedTexture{};
        }
        return LoadedTexture{std::move(*texture), size};
    };

    auto [background_texture, background_size] = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/wall.png");
    auto [forest_texture, forest_size] = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/forest.png");
    auto [mountains_texture, mountains_size] = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/mountains.png");
    auto [swords_texture, swords_size] = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/crossed-swords.png");
    if (!background_texture || !forest_texture || !mountains_texture ||
        !swords_texture) {
        return 1;
    }

    loom::ui::UiRenderTarget ui(renderer);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }
    ui.textures().registerTexture("wall", background_texture.view(),
                                  background_size);
    ui.textures().registerTexture("forest", forest_texture.view(),
                                  forest_size);
    ui.textures().registerTexture("mountains", mountains_texture.view(),
                                  mountains_size);
    ui.textures().registerTexture("swords", swords_texture.view(),
                                  swords_size);

    loom::ui::UIManager ui_manager;
    ui_manager.setResourceRegistry(&ui.textures());

    loom::ui::UiText ui_text(renderer, atlas);
    if (!ui_text.valid()) {
        std::fprintf(stderr, "UiText initialization failed\n");
        return 1;
    }
    ui_manager.setTextRenderer(&ui_text);

    const uint32_t window_width = window.width();
    const uint32_t window_height = window.height();
    const float icon_size = 72.0f;
    const float icon_y = 430.0f;
    const float icon_x[3] = {390.0f, 540.0f, 690.0f};
    const char* icon_keys[3] = {"forest", "mountains", "swords"};
    for (int i = 0; i < 3; ++i) {
        auto picture = std::make_shared<loom::ui::UIPicture>();
        picture->setTexture(icon_keys[i]);
        picture->setPosition({icon_x[i], icon_y});
        picture->setSize({icon_size, icon_size});
        picture->setFitToSize(true);
        picture->setHoverEffect(false);
        ui_manager.addWidget(std::move(picture));
    }

    const auto to_color = [](const glm::vec4& color) {
        return loom::ui::Color{
            static_cast<std::uint8_t>(color.r * 255.0f),
            static_cast<std::uint8_t>(color.g * 255.0f),
            static_cast<std::uint8_t>(color.b * 255.0f),
            static_cast<std::uint8_t>(color.a * 255.0f)};
    };
    const auto add_label = [&](std::string text, int size,
                               const glm::vec4& color, float x, float y) {
        auto label = std::make_shared<loom::ui::UILabel>();
        label->setText(std::move(text));
        label->setCharacterSize(static_cast<unsigned>(size));
        label->setTextColor(to_color(color));
        label->setPosition({x, y});
        label->setSize({600.0f, 0.0f});
        ui_manager.addWidget(std::move(label));
    };

    add_label("UI Overlay", 40, glm::vec4(0.96f, 0.97f, 1.0f, 1.0f),
              392.0f, 220.0f);
    add_label("2D panel | image quads | FreeType text", 22,
              glm::vec4(0.45f, 0.82f, 1.0f, 1.0f), 392.0f, 278.0f);
    add_label("Forest", 20, glm::vec4(0.82f, 0.86f, 0.92f, 1.0f),
              icon_x[0], 520.0f);
    add_label("Mountains", 20, glm::vec4(0.82f, 0.86f, 0.92f, 1.0f),
              icon_x[1], 520.0f);
    add_label("Swords", 20, glm::vec4(0.82f, 0.86f, 0.92f, 1.0f),
              icon_x[2], 520.0f);
    add_label("Panel, image quads and text share one UI pass.", 18,
              glm::vec4(0.6f, 0.66f, 0.76f, 1.0f), 392.0f, 574.0f);

    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                using loom::ui::Color;

                ui.begin(window_width, window_height);

                ui.drawTexture(
                    {{0.0f, 0.0f},
                     {static_cast<float>(window_width),
                      static_cast<float>(window_height)}},
                    background_texture.view(), {{0.0f, 0.0f}, {1.0f, 1.0f}},
                    Color{97, 107, 128, 255});

                ui.fillRect({{330.0f, 170.0f}, {620.0f, 460.0f}},
                            Color{115, 128, 153, 128});
                ui.fillRect({{340.0f, 180.0f}, {600.0f, 440.0f}},
                            Color{9, 11, 17, 217});

                for (float x : icon_x) {
                    ui.fillRect({{x - 10.0f, icon_y - 10.0f},
                                 {icon_size + 20.0f, icon_size + 20.0f}},
                                Color{26, 31, 41, 230});
                }

                ui_manager.draw(ui);

                ui.end(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [](const loom::FrameContext&) { return true; });
}
