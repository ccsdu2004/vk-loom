#include <loom/Loom.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_TEXTURED_SHADER_DIR
#define LOOM_TEXTURED_SHADER_DIR "shaders"
#endif

namespace {

std::vector<std::uint8_t> makeCheckerboard(uint32_t width, uint32_t height) {
    std::vector<std::uint8_t> pixels(
        static_cast<size_t>(width) * height * 4u);
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            const bool light = ((x / 32u) + (y / 32u)) % 2u == 0u;
            const size_t offset =
                (static_cast<size_t>(y) * width + x) * 4u;
            pixels[offset + 0] = light ? 230u : 40u;
            pixels[offset + 1] = light ? 180u : 90u;
            pixels[offset + 2] = light ? 90u : 160u;
            pixels[offset + 3] = 255u;
        }
    }
    return pixels;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = std::atoi(argv[++i]);
        }
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Textured Quad",
        .width = 960,
        .height = 640,
        .resizable = true,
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

    constexpr uint32_t kTextureSize = 256;
    std::vector<std::uint8_t> pixels =
        makeCheckerboard(kTextureSize, kTextureSize);
    auto texture_result = renderer.createTexture(
        loom::TextureDesc{
            .format = loom::TextureFormat::RGBA8_SRGB,
            .width = kTextureSize,
            .height = kTextureSize,
        },
        std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(pixels.data()),
            pixels.size()));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto texture = std::move(*texture_result);

    const glm::vec3 positions[4] = {
        {-0.5f, -0.5f, 0.0f},
        {0.5f, -0.5f, 0.0f},
        {0.5f, 0.5f, 0.0f},
        {-0.5f, 0.5f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 0.0f},
        {1.0f, 0.0f},
        {1.0f, 1.0f},
        {0.0f, 1.0f},
    };
    loom::MeshData quad = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    quad.indices = {0, 1, 2, 0, 2, 3};
    if (!quad.validate()) {
        std::fprintf(stderr, "quad mesh validation failed\n");
        return 1;
    }

    auto mesh_result = renderer.createMesh(std::move(quad));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXTURED_SHADER_DIR) + "/quad.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXTURED_SHADER_DIR) + "/quad.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    auto bound = material.get()->setTexture(0, texture.view());
    if (!bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        auto written = material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        if (!written) {
            std::fprintf(stderr, "setUniform failed: %s\n",
                         written.error().message.c_str());
            return 1;
        }

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.5f,
            glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.draw(mesh, material, world);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
