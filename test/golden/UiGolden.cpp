#include <loom/Loom.h>
#include <loom_ext/ui/UiRenderTarget.h>

#include <CLI/CLI.hpp>

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 1;
    uint32_t size = 64;
    std::string output;
    CLI::App app{"Loom headless UI golden scene"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Square render size");
    app.add_option("--output", output, "PPM output path");
    CLI11_PARSE(app, argc, argv);

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    std::vector<std::byte> icon_pixels(4 * 4 * 4);
    for (std::size_t i = 0; i < icon_pixels.size(); i += 4) {
        icon_pixels[i + 0] = std::byte{0xF2};
        icon_pixels[i + 1] = std::byte{0xA6};
        icon_pixels[i + 2] = std::byte{0x4B};
        icon_pixels[i + 3] = std::byte{0xFF};
    }
    auto icon = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 4,
                          .height = 4},
        std::span<const std::byte>(icon_pixels));
    if (!icon) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     icon.error().message.c_str());
        return 1;
    }

    loom::ui::UiRenderTarget ui(renderer, LOOM_UI_GOLDEN_SHADER_DIR);
    ui.setStencilEnabled(true);
    if (!ui.valid()) {
        std::fprintf(stderr, "UiRenderTarget initialization failed\n");
        return 1;
    }

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        const auto depth = builder.createDepth(
            "ui_depth", {.format = loom::DepthFormat::D24S8});
        offscreen = builder.createTexture(
            "ui_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = size,
                              .height = size});
        builder.write(depth);
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                using loom::ui::Color;
                const float extent = static_cast<float>(size);
                ui.begin(size, size);
                ui.fillRect({{0.0f, 0.0f}, {extent, extent}},
                            Color{24, 28, 36, 255});
                ui.fillRect({{4.0f, 4.0f}, {extent - 8.0f, extent - 8.0f}},
                            Color{60, 80, 120, 255}, 8.0f);
                ui.pushClipRounded({{8.0f, 8.0f}, {20.0f, 20.0f}}, 6.0f);
                ui.drawTexture({{8.0f, 8.0f}, {20.0f, 20.0f}},
                               icon->view(), {{0.0f, 0.0f}, {1.0f, 1.0f}},
                               Color{255, 255, 255, 255});
                ui.popClip();
                ui.fillRect({{32.0f, 12.0f}, {24.0f, 10.0f}},
                            Color{230, 80, 60, 255}, 4.0f);
                ui.end(command_buffer);
            });
    });
    renderer.graph().addPass("readback", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle target = builder.createTexture(
            "readback_target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 1,
                              .height = 1});
        builder.read(loom::ResourceHandle{offscreen});
        builder.write(loom::ResourceHandle{target});
        builder.setCallback(
            [](loom::CommandBuffer&, const loom::FrameParams&) {});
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
    std::printf("ui_golden: rendered %ux%u UI scene\n", size, size);
    return 0;
}
