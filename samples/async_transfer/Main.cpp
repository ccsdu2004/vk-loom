#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <vulkan/vulkan.h>

#include <CLI/CLI.hpp>

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int frames = 2;
    uint32_t size = 256;
    std::string output;
    CLI::App app{"Loom async_transfer sample"};
    app.add_option("--frames", frames, "Frames to render while uploads settle");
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

    const loom::DeviceCapabilities& capabilities = renderer.capabilities();
    std::printf("async_transfer: dedicated transfer queue = %s\n",
                capabilities.dedicated_transfer_queue ? "yes" : "no");

    auto mesh_result = loom::geometry::makeTriangle(
        loom::geometry::TriangleOptions{});
    if (!mesh_result) {
        std::fprintf(stderr, "makeTriangle failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    loom::MeshData mesh_data = std::move(*mesh_result);
    const std::span<const std::byte> vertex_bytes(mesh_data.vertex_data);

    auto vertex_upload = renderer.uploadBufferAsync(
        loom::BufferDesc{
            .size_bytes = static_cast<uint64_t>(vertex_bytes.size()),
            .usage_flags = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        },
        vertex_bytes);
    if (!vertex_upload) {
        std::fprintf(stderr, "uploadBufferAsync failed: %s\n",
                     vertex_upload.error().message.c_str());
        return 1;
    }

    std::vector<std::byte> texture_pixels(4 * 4 * 4);
    for (std::size_t y = 0; y < 4; ++y) {
        for (std::size_t x = 0; x < 4; ++x) {
            const std::size_t index = (y * 4 + x) * 4;
            texture_pixels[index + 0] =
                static_cast<std::byte>(32 + x * 56);
            texture_pixels[index + 1] =
                static_cast<std::byte>(64 + y * 48);
            texture_pixels[index + 2] = std::byte{0xC0};
            texture_pixels[index + 3] = std::byte{0xFF};
        }
    }
    auto texture_upload = renderer.uploadTextureAsync(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 4,
                          .height = 4},
        std::span<const std::byte>(texture_pixels));
    if (!texture_upload) {
        std::fprintf(stderr, "uploadTextureAsync failed: %s\n",
                     texture_upload.error().message.c_str());
        return 1;
    }

    // Render a few empty frames while the transfer queue drains.
    const int render_count = frames > 0 ? frames : 1;
    for (int frame = 0; frame < render_count; ++frame) {
        renderer.beginFrame();
        renderer.endFrame();
    }
    if (auto waited = renderer.waitAsyncUpload(vertex_upload->token); !waited) {
        std::fprintf(stderr, "waitAsyncUpload failed: %s\n",
                     waited.error().message.c_str());
        return 1;
    }
    if (auto waited = renderer.waitAsyncUpload(texture_upload->token);
        !waited) {
        std::fprintf(stderr, "waitAsyncUpload failed: %s\n",
                     waited.error().message.c_str());
        return 1;
    }

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_ASYNC_TRANSFER_SHADER_DIR) + "/triangle.vert.spv",
        .fragment_shader =
            std::string(LOOM_ASYNC_TRANSFER_SHADER_DIR) + "/triangle.frag.spv",
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    if (auto bound = material.get()->setTexture(0, texture_upload->texture.view());
        !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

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
                command_buffer.bindVertexBuffer(0, vertex_upload->buffer.view());
                command_buffer.bindMaterial(material.view(), mesh_data.layout);
                command_buffer.draw(3);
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

    renderer.beginFrame();
    renderer.endFrame();

    loom::detail::rendererWaitIdle(renderer);
    auto pixels = renderer.readTexture(offscreen);
    if (!pixels) {
        std::fprintf(stderr, "readTexture failed: %s\n",
                     pixels.error().message.c_str());
        return 1;
    }
    bool non_zero = false;
    const std::span<const std::byte> bytes(*pixels);
    for (std::size_t i = 0; i + 3 < bytes.size(); i += 4) {
        if (bytes[i] != std::byte{0} || bytes[i + 1] != std::byte{0} ||
            bytes[i + 2] != std::byte{0}) {
            non_zero = true;
            break;
        }
    }
    if (!non_zero) {
        std::fprintf(stderr, "async upload produced an empty image\n");
        return 1;
    }

    if (!output.empty()) {
        if (auto saved = renderer.saveTexture(offscreen, output); !saved) {
            std::fprintf(stderr, "saveTexture failed: %s\n",
                         saved.error().message.c_str());
            return 1;
        }
    }

    std::printf(
        "async_transfer: uploaded %zu vertex bytes and a 4x4 texture\n",
        vertex_bytes.size());
    return 0;
}
