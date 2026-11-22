#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

int main(int argc, char** argv) {
    int frames = 2;
    uint32_t size = 256;
    std::string output;
    CLI::App app{"Loom headless_offscreen sample"};
    app.add_option("--frames", frames,
                   "Number of offscreen frames to render");
    app.add_option("--size", size, "Offscreen square size");
    app.add_option("--output", output,
                   "Optional PPM output path for the rendered image");
    CLI11_PARSE(app, argc, argv);

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    auto mesh_result =
        renderer.createMesh(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = std::string(LOOM_HEADLESS_SHADER_DIR) +
                         "/triangle.vert.spv",
        .fragment_shader = std::string(LOOM_HEADLESS_SHADER_DIR) +
                           "/triangle.frag.spv",
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("offscreen", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "offscreen",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = size,
                              .height = size});
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.draw(
                    static_cast<uint32_t>(draw_mesh.vertexCount()));
            });
    });
    renderer.graph().addPass("readback", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle target = builder.createTexture(
            "readback_target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = 1,
                              .height = 1});
        builder.read(loom::ResourceHandle{offscreen});
        builder.write(loom::ResourceHandle{target});
        builder.setCallback(
            [](loom::CommandBuffer&, const loom::FrameParams&) {});
    });

    const int render_count = frames > 0 ? frames : 1;
    for (int frame = 0; frame < render_count; ++frame) {
        const loom::FrameContext context = renderer.beginFrame();
        (void)context;
        renderer.endFrame();
    }

    loom::detail::rendererWaitIdle(renderer);
    auto pixels = renderer.readTexture(offscreen);
    if (!pixels) {
        std::fprintf(stderr, "readTexture failed: %s\n",
                     pixels.error().message.c_str());
        return 1;
    }

    bool non_zero = false;
    const std::span<const std::byte> bytes(*pixels);
    for (size_t i = 0; i + 3 < bytes.size(); i += 4) {
        if (bytes[i] != std::byte{0} || bytes[i + 1] != std::byte{0} ||
            bytes[i + 2] != std::byte{0}) {
            non_zero = true;
            break;
        }
    }
    if (!non_zero) {
        std::fprintf(stderr, "offscreen image is empty\n");
        return 1;
    }

    if (!output.empty()) {
        auto saved = renderer.saveTexture(offscreen, output);
        if (!saved) {
            std::fprintf(stderr, "saveTexture failed: %s\n",
                         saved.error().message.c_str());
            return 1;
        }
    }

    std::printf("headless offscreen: %ux%u, %zu bytes, %d frame(s)\n",
                size, size, bytes.size(), render_count);
    return 0;
}
