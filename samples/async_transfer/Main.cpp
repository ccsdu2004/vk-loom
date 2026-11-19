#include <loom/Loom.h>
#include <loom/builtin/Meshes.h>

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
    CLI::App app{"Loom async_transfer sample"};
    app.add_option("--frames", frames, "Frames to render while uploads settle");
    app.add_option("--size", size, "Offscreen square size");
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

    loom::MeshData mesh_data = loom::builtin::meshes::triangle();
    const std::span<const std::byte> vertex_bytes(mesh_data.vertex_data);

    auto vertex_upload = renderer.uploadBufferAsync(
        loom::BufferDesc{
            .size_bytes = static_cast<uint64_t>(vertex_bytes.size()),
            .usage_flags = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        },
        vertex_bytes);
    if (!vertex_upload) {
        std::fprintf(stderr, "uploadBufferAsync failed: %s\n",
                     vertex_upload.error().message
                         .c_str());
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


    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_ASYNC_TRANSFER_SHADER_DIR) + "/triangle.vert.spv",
        .fragment_shader =
            std::string(LOOM_ASYNC_TRANSFER_SHADER_DIR) + "/triangle.frag.spv",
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

    std::printf("async_transfer: uploaded %zu vertex bytes\n",
                vertex_bytes.size());
    return 0;
}
