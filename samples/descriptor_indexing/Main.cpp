#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

loom::TextureOwner makeSolid(loom::Renderer& renderer, glm::u8vec4 color) {
    std::vector<std::byte> pixels(4 * 4 * 4);
    for (size_t i = 0; i < 4 * 4; ++i) {
        pixels[i * 4 + 0] = static_cast<std::byte>(color.r);
        pixels[i * 4 + 1] = static_cast<std::byte>(color.g);
        pixels[i * 4 + 2] = static_cast<std::byte>(color.b);
        pixels[i * 4 + 3] = static_cast<std::byte>(color.a);
    }
    auto texture = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 4,
                          .height = 4},
        std::span<const std::byte>(pixels));
    if (!texture) {
        return {};
    }
    return std::move(*texture);
}

}  // namespace

int main(int argc, char** argv) {
    uint32_t size = 128;
    int frames = 1;
    std::string output;
    CLI::App app{"Loom descriptor_indexing sample"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Offscreen square size");
    app.add_option("--output", output, "Optional PPM output path");
    CLI11_PARSE(app, argc, argv);

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    if (!renderer.capabilities().runtime_descriptor_array) {
        std::printf(
            "descriptor_indexing: runtime descriptor arrays are not "
            "supported, skipping\n");
        return 0;
    }

    loom::TextureOwner red = makeSolid(renderer, glm::u8vec4{230, 40, 40, 255});
    loom::TextureOwner green =
        makeSolid(renderer, glm::u8vec4{40, 230, 60, 255});
    if (!red || !green) {
        std::fprintf(stderr, "createTexture failed\n");
        return 1;
    }

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = std::string(LOOM_DESCRIPTOR_INDEXING_SHADER_DIR) +
                         "/fullscreen.vert.spv",
        .fragment_shader = std::string(LOOM_DESCRIPTOR_INDEXING_SHADER_DIR) +
                           "/indexed.frag.spv",
        .image_views = {{.binding = 0,
                         .descriptor_count = 1,
                         .sampler = {},
                         .element_samplers = {
                             loom::SamplerDesc{
                                 .mag_filter = loom::FilterMode::Nearest,
                                 .min_filter = loom::FilterMode::Nearest},
                             loom::SamplerDesc{}},
                         .runtime_array = true,
                         .max_descriptors = 4}},
        .requires_depth = false,
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    std::vector<loom::TextureHandle> textures{red.view(), green.view()};
    if (auto bound = material.get()->setTextures(0, textures); !bound) {
        std::fprintf(stderr, "setTextures failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    const loom::VertexLayout empty_layout{};

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("offscreen", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "offscreen",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = size,
                              .height = size});
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindMaterial(material.view(), empty_layout);
                command_buffer.draw(3);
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
    auto pixels = renderer.readTexture(offscreen);
    if (!pixels) {
        std::fprintf(stderr, "readTexture failed: %s\n",
                     pixels.error().message.c_str());
        return 1;
    }

    bool saw_red = false;
    bool saw_green = false;
    const std::span<const std::byte> bytes(*pixels);
    for (std::size_t i = 0; i + 3 < bytes.size(); i += 4) {
        const int r = std::to_integer<int>(bytes[i]);
        const int g = std::to_integer<int>(bytes[i + 1]);
        saw_red = saw_red || (r > 200 && g < 80);
        saw_green = saw_green || (g > 200 && r < 80);
    }
    if (!saw_red || !saw_green) {
        std::fprintf(stderr,
                     "descriptor_indexing: expected both array textures to be "
                     "sampled (red=%d green=%d)\n",
                     saw_red, saw_green);
        return 1;
    }

    if (!output.empty()) {
        if (auto saved = renderer.saveTexture(offscreen, output); !saved) {
            std::fprintf(stderr, "saveTexture failed: %s\n",
                         saved.error().message.c_str());
            return 1;
        }
    }

    std::printf("descriptor_indexing: sampled runtime array with %zu entries\n",
                textures.size());
    return 0;
}
