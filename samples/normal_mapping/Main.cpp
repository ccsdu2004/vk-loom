#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr float kPi = 3.14159265359f;

struct PlaneVertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec4 tangent;
};

loom::MeshData makePlane() {
    const glm::vec3 positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 1.0f}, {2.0f, 1.0f}, {2.0f, 0.0f}, {0.0f, 0.0f}};
    std::vector<PlaneVertex> vertices;
    vertices.reserve(4);
    for (int index = 0; index < 4; ++index) {
        vertices.push_back({positions[index], glm::vec3(0.0f, 0.0f, 1.0f),
                            texcoords[index], glm::vec4(1.0f, 0.0f, 0.0f, 1.0f)});
    }
    const uint32_t indices[6] = {0, 1, 2, 0, 2, 3};
    const loom::VertexLayout layout{
        .stride = static_cast<uint32_t>(sizeof(PlaneVertex)),
        .attributes = {
            {0, loom::VertexFormat::FLOAT3,
             static_cast<uint32_t>(offsetof(PlaneVertex, position))},
            {1, loom::VertexFormat::FLOAT3,
             static_cast<uint32_t>(offsetof(PlaneVertex, normal))},
            {2, loom::VertexFormat::FLOAT2,
             static_cast<uint32_t>(offsetof(PlaneVertex, uv))},
            {3, loom::VertexFormat::FLOAT4,
             static_cast<uint32_t>(offsetof(PlaneVertex, tangent))},
        },
    };
    return loom::mesh_data::fromInterleavedIndexed(
        std::span<const PlaneVertex>(vertices),
        std::span<const uint32_t>(indices, 6), layout);
}

std::vector<std::byte> makeNormalMap(uint32_t size) {
    const auto height = [size](int x, int y) {
        const float u =
            2.0f * kPi * static_cast<float>(x) / static_cast<float>(size);
        const float v =
            2.0f * kPi * static_cast<float>(y) / static_cast<float>(size);
        return 0.35f * std::sin(u * 3.0f) * std::cos(v * 2.0f) +
               0.22f * std::sin((u + v) * 4.0f) +
               0.14f * std::cos(u * 7.0f - v * 3.0f);
    };

    std::vector<std::byte> pixels(size * size * 4u);
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            const float left =
                height(static_cast<int>((x + size - 1) % size),
                       static_cast<int>(y));
            const float right =
                height(static_cast<int>((x + 1) % size),
                       static_cast<int>(y));
            const float down =
                height(static_cast<int>(x),
                       static_cast<int>((y + size - 1) % size));
            const float up =
                height(static_cast<int>(x),
                       static_cast<int>((y + 1) % size));
            const glm::vec3 normal = glm::normalize(
                glm::vec3(-(right - left) * 5.0f,
                          -(up - down) * 5.0f, 1.0f));
            const size_t offset = (static_cast<size_t>(y) * size + x) * 4u;
            pixels[offset + 0] = static_cast<std::byte>(
                static_cast<uint8_t>((normal.x * 0.5f + 0.5f) * 255.0f));
            pixels[offset + 1] = static_cast<std::byte>(
                static_cast<uint8_t>((normal.y * 0.5f + 0.5f) * 255.0f));
            pixels[offset + 2] = static_cast<std::byte>(
                static_cast<uint8_t>((normal.z * 0.5f + 0.5f) * 255.0f));
            pixels[offset + 3] = std::byte{0xFF};
        }
    }
    return pixels;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom normal_mapping sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Normal Mapping",
        .width = 1280,
        .height = 720,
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

    auto imported = loom::importTexture(
        std::string(LOOM_DATA_DIR) + "/images/wall.png");
    if (!imported) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }
    loom::TextureDesc albedo_desc = imported->desc;
    albedo_desc.mip_levels = 6;
    auto albedo_result = renderer.createTexture(
        albedo_desc, std::span<const std::byte>(imported->pixels));
    if (!albedo_result) {
        std::fprintf(stderr, "createTexture (albedo) failed: %s\n",
                     albedo_result.error().message.c_str());
        return 1;
    }
    auto albedo = std::move(*albedo_result);

    const uint32_t normal_size = 256;
    std::vector<std::byte> normal_pixels = makeNormalMap(normal_size);
    loom::TextureDesc normal_desc;
    normal_desc.format = loom::TextureFormat::RGBA8_UNORM;
    normal_desc.width = normal_size;
    normal_desc.height = normal_size;
    normal_desc.mip_levels = 6;
    auto normal_result = renderer.createTexture(
        normal_desc, std::span<const std::byte>(normal_pixels));
    if (!normal_result) {
        std::fprintf(stderr, "createTexture (normal) failed: %s\n",
                     normal_result.error().message.c_str());
        return 1;
    }
    auto normal_map = std::move(*normal_result);

    auto plane_result = renderer.createMesh(makePlane());
    if (!plane_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     plane_result.error().message.c_str());
        return 1;
    }
    auto plane = std::move(*plane_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_NORMAL_SHADER_DIR) + "/normal.vert.spv",
        .fragment_shader =
            std::string(LOOM_NORMAL_SHADER_DIR) + "/normal.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
                            {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{0}, {6}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setTexture(0, albedo.view());
    (void)material.get()->setTexture(6, normal_map.view());
    const glm::vec4 tint(1.0f);
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material.get()->setUniform(3, std::as_bytes(tint_span));

    loom::samples::FontAtlas font;
    loom::samples::FontAtlasOptions atlas_options;
    atlas_options.sizes = {13, 14, 20};
    atlas_options.sample_text =
        "Normal Mapping Tangent-space normal map moving light "
        "FPS Test surface bumps";
    auto atlas_result = loom::samples::FontAtlas::load(
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf", atlas_options);
    if (!atlas_result) {
        std::fprintf(stderr, "%s\n", atlas_result.error().message.c_str());
        return 1;
    }
    font = std::move(*atlas_result);

    loom::samples::TextRenderer text_renderer;
    loom::samples::TextRendererOptions text_options;
    text_options.shader_dir = LOOM_TEXT_SHADER_DIR;
    auto text_result =
        loom::samples::TextRenderer::create(renderer, font, text_options);
    if (!text_result) {
        std::fprintf(stderr, "TextRenderer::create failed: %s\n",
                     text_result.error().message.c_str());
        return 1;
    }
    text_renderer = std::move(*text_result);

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 3.2f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    renderer.graph().clear();
    renderer.graph().addPass("normal", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& mesh = *plane.get();
                command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(mesh.indexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(mesh.indexCount()));
                text_renderer.draw(command_buffer);
            });
    });

    float last_time = -1.0f;
    float fps = 0.0f;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            if (last_time >= 0.0f) {
                const float delta = time - last_time;
                if (delta > 0.0f) {
                    const float instant = 1.0f / delta;
                    fps = fps == 0.0f ? instant
                                      : fps * 0.9f + instant * 0.1f;
                }
            }
            last_time = time;

            char fps_text[64];
            std::snprintf(fps_text, sizeof(fps_text), "FPS       %.1f", fps);
            const std::vector<loom::samples::TextLine> lines = {
                {"Normal Mapping",
                 20, glm::vec4(0.95f, 0.97f, 1.0f, 1.0f), loom::samples::TextStyle{true}},
                {"Tangent-space normal map + moving point light",
                 13, glm::vec4(0.45f, 0.85f, 1.0f, 1.0f), {}},
                {fps_text,
                 13, glm::vec4(0.45f, 1.0f, 0.55f, 1.0f), {}},
                {"Test: diffuse / specular respond to surface bumps",
                 13, glm::vec4(0.8f, 0.84f, 0.92f, 1.0f), {}},
            };

            loom::samples::TextLayoutOptions layout;
            layout.align = loom::samples::TextAlign::Left;
            layout.x = 22.0f;
            layout.y = 20.0f;
            layout.vertical_align = loom::samples::TextVerticalAlign::Top;
            layout.background = true;
            layout.background_color = glm::vec4(0.03f, 0.04f, 0.06f, 0.78f);
            layout.padding = 8.0f;
            layout.line_gap = 4.0f;
            if (auto updated = text_renderer.update(
                    renderer, font, lines, window.width(), window.height(),
                    layout);
                !updated) {
                std::fprintf(stderr, "TextRenderer::update failed: %s\n",
                             updated.error().message.c_str());
                return false;
            }

            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(glm::vec3(0.0f, 0.0f, 3.2f), glm::vec3(0.0f),
                          glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));

            glm::mat4 world = glm::rotate(
                glm::mat4(1.0f), 0.12f, glm::vec3(0.0f, 1.0f, 0.0f));
            world = glm::rotate(world, -0.08f, glm::vec3(1.0f, 0.0f, 0.0f));
            const std::span<const glm::mat4> world_span(&world, 1);
            (void)material.get()->setUniform(1, std::as_bytes(world_span));

            const glm::vec4 light(
                std::cos(time) * 2.2f, std::sin(time * 0.7f) * 1.6f, 2.2f,
                1.0f);
            const std::span<const glm::vec4> light_span(&light, 1);
            (void)material.get()->setUniform(4, std::as_bytes(light_span));

            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);
            (void)material.get()->setUniform(5, std::as_bytes(camera_span));
            return true;
        });
}
