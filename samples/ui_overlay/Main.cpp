#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct SolidVertex {
    glm::vec2 position;
    glm::vec4 color;
};

glm::vec2 toNdc(float x, float y, uint32_t width, uint32_t height) {
    return glm::vec2(2.0f * x / width - 1.0f, 2.0f * y / height - 1.0f);
}

loom::MeshData makeImageQuad(float x, float y, float width, float height,
                             uint32_t window_width,
                             uint32_t window_height) {
    const glm::vec2 p0 = toNdc(x, y, window_width, window_height);
    const glm::vec2 p1 =
        toNdc(x + width, y, window_width, window_height);
    const glm::vec2 p2 =
        toNdc(x + width, y + height, window_width, window_height);
    const glm::vec2 p3 =
        toNdc(x, y + height, window_width, window_height);
    const glm::vec3 positions[4] = {
        {p0, 0.0f}, {p1, 0.0f}, {p2, 0.0f}, {p3, 0.0f}};
    const glm::vec2 texcoords[4] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
    loom::MeshData mesh = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    mesh.indices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

loom::MeshData makeFullscreenQuad() {
    const glm::vec3 positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
    loom::MeshData mesh = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    mesh.indices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

void appendSolidRect(std::vector<SolidVertex>& vertices,
                     std::vector<uint32_t>& indices, float x, float y,
                     float width, float height, const glm::vec4& color,
                     uint32_t window_width, uint32_t window_height) {
    const uint32_t base = static_cast<uint32_t>(vertices.size());
    const glm::vec2 p0 = toNdc(x, y, window_width, window_height);
    const glm::vec2 p1 =
        toNdc(x + width, y, window_width, window_height);
    const glm::vec2 p2 =
        toNdc(x + width, y + height, window_width, window_height);
    const glm::vec2 p3 =
        toNdc(x, y + height, window_width, window_height);
    vertices.push_back({p0, color});
    vertices.push_back({p1, color});
    vertices.push_back({p2, color});
    vertices.push_back({p3, color});
    const uint32_t rect_indices[6] = {base, base + 1, base + 2,
                                      base, base + 2, base + 3};
    indices.insert(indices.end(), rect_indices, rect_indices + 6);
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    CLI::App app{"Loom ui_overlay sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    CLI11_PARSE(app, argc, argv);

    using loom::samples::FontAtlas;
    using loom::samples::TextBlock;
    using loom::samples::TextLayoutOptions;
    using loom::samples::TextLine;
    using loom::samples::TextRenderer;
    using loom::samples::TextStyle;

    FontAtlas atlas;
    std::string error;
    const std::vector<int> sizes = {18, 20, 22, 40};
    if (!atlas.load(font_path, std::span<const int>(sizes),
                    "UI Overlay Panel Forest Mountains Swords "
                    "2D panel image quads FreeType text",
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
        auto imported = loom::importTexture(path);
        if (!imported) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         imported.error().message.c_str());
            return loom::TextureOwner{};
        }
        auto texture = renderer.createTexture(
            imported->desc, std::span<const std::byte>(imported->pixels));
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return loom::TextureOwner{};
        }
        return std::move(*texture);
    };

    auto background_texture = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/wall.png");
    auto forest_texture = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/forest.png");
    auto mountains_texture = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/mountains.png");
    auto swords_texture = load_texture(
        std::string(LOOM_DATA_DIR) + "/images/crossed-swords.png");
    if (!background_texture || !forest_texture || !mountains_texture ||
        !swords_texture) {
        return 1;
    }

    const auto create_textured_material = [&](loom::TextureHandle texture,
                                              glm::vec4 tint) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_UI_SHADER_DIR) + "/ui_texture.vert.spv",
            .fragment_shader =
                std::string(LOOM_UI_SHADER_DIR) + "/ui_texture.frag.spv",
            .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0}},
            .depth_test = false,
            .depth_write = false,
            .blend_mode = loom::BlendMode::AlphaBlend,
            .cull_mode = loom::CullMode::None,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)created->get()->setTexture(0, texture);
        const std::span<const glm::vec4> tint_span(&tint, 1);
        (void)created->get()->setUniform(1, std::as_bytes(tint_span));
        return std::move(*created);
    };

    auto background_material = create_textured_material(
        background_texture.view(), glm::vec4(0.38f, 0.42f, 0.5f, 1.0f));
    auto forest_material =
        create_textured_material(forest_texture.view(), glm::vec4(1.0f));
    auto mountains_material =
        create_textured_material(mountains_texture.view(), glm::vec4(1.0f));
    auto swords_material =
        create_textured_material(swords_texture.view(), glm::vec4(1.0f));
    if (!background_material || !forest_material || !mountains_material ||
        !swords_material) {
        return 1;
    }

    auto solid_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = std::string(LOOM_UI_SHADER_DIR) + "/ui_solid.vert.spv",
        .fragment_shader =
            std::string(LOOM_UI_SHADER_DIR) + "/ui_solid.frag.spv",
        .depth_test = false,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!solid_material_result) {
        std::fprintf(stderr, "createMaterial (solid) failed: %s\n",
                     solid_material_result.error().message.c_str());
        return 1;
    }
    auto solid_material = std::move(*solid_material_result);

    TextRenderer text_renderer;
    if (!text_renderer.initialize(renderer, atlas, LOOM_TEXT_SHADER_DIR,
                                  error)) {
        std::fprintf(stderr, "TextRenderer::initialize failed: %s\n",
                     error.c_str());
        return 1;
    }

    const uint32_t window_width = window.width();
    const uint32_t window_height = window.height();
    const float icon_size = 72.0f;
    const float icon_y = 430.0f;
    const float icon_x[3] = {390.0f, 540.0f, 690.0f};

    std::vector<SolidVertex> solid_vertices;
    std::vector<uint32_t> solid_indices;
    appendSolidRect(solid_vertices, solid_indices, 330.0f, 170.0f, 620.0f,
                    460.0f, glm::vec4(0.45f, 0.5f, 0.6f, 0.5f),
                    window_width, window_height);
    appendSolidRect(solid_vertices, solid_indices, 340.0f, 180.0f, 600.0f,
                    440.0f, glm::vec4(0.035f, 0.045f, 0.065f, 0.85f),
                    window_width, window_height);
    for (float x : icon_x) {
        appendSolidRect(solid_vertices, solid_indices, x - 10.0f,
                        icon_y - 10.0f, icon_size + 20.0f,
                        icon_size + 20.0f,
                        glm::vec4(0.1f, 0.12f, 0.16f, 0.9f), window_width,
                        window_height);
    }

    const loom::VertexLayout solid_layout{
        .stride = static_cast<uint32_t>(sizeof(SolidVertex)),
        .attributes = {
            {0, loom::VertexFormat::FLOAT2,
             static_cast<uint32_t>(offsetof(SolidVertex, position))},
            {1, loom::VertexFormat::FLOAT4,
             static_cast<uint32_t>(offsetof(SolidVertex, color))},
        },
    };
    auto solid_mesh_result = renderer.createMesh(
        loom::mesh_data::fromInterleavedIndexed(
            std::span<const SolidVertex>(solid_vertices),
            std::span<const uint32_t>(solid_indices), solid_layout));
    if (!solid_mesh_result) {
        std::fprintf(stderr, "createMesh (solid) failed: %s\n",
                     solid_mesh_result.error().message.c_str());
        return 1;
    }
    auto solid_mesh = std::move(*solid_mesh_result);

    auto background_mesh_result =
        renderer.createMesh(makeFullscreenQuad());
    auto forest_mesh_result = renderer.createMesh(
        makeImageQuad(icon_x[0], icon_y, icon_size, icon_size,
                      window_width, window_height));
    auto mountains_mesh_result = renderer.createMesh(
        makeImageQuad(icon_x[1], icon_y, icon_size, icon_size,
                      window_width, window_height));
    auto swords_mesh_result = renderer.createMesh(
        makeImageQuad(icon_x[2], icon_y, icon_size, icon_size,
                      window_width, window_height));
    if (!background_mesh_result || !forest_mesh_result ||
        !mountains_mesh_result || !swords_mesh_result) {
        std::fprintf(stderr, "createMesh (image quad) failed\n");
        return 1;
    }
    auto background_mesh = std::move(*background_mesh_result);
    auto forest_mesh = std::move(*forest_mesh_result);
    auto mountains_mesh = std::move(*mountains_mesh_result);
    auto swords_mesh = std::move(*swords_mesh_result);

    const auto make_block = [&](std::string text, int size, glm::vec4 color,
                                float x, float y) {
        TextBlock block;
        block.lines.push_back({std::move(text), TextStyle{size, color}});
        block.layout.align = TextLayoutOptions::Align::Left;
        block.layout.x = x;
        block.layout.y = y;
        block.layout.center_vertically = false;
        return block;
    };

    std::vector<TextBlock> text_blocks;
    text_blocks.push_back(make_block("UI Overlay", 40,
                                     glm::vec4(0.96f, 0.97f, 1.0f, 1.0f),
                                     392.0f, 220.0f));
    text_blocks.push_back(make_block(
        "2D panel · image quads · FreeType text", 22,
        glm::vec4(0.45f, 0.82f, 1.0f, 1.0f), 392.0f, 278.0f));
    text_blocks.push_back(make_block("Forest", 20,
                                     glm::vec4(0.82f, 0.86f, 0.92f, 1.0f),
                                     icon_x[0], 520.0f));
    text_blocks.push_back(make_block("Mountains", 20,
                                     glm::vec4(0.82f, 0.86f, 0.92f, 1.0f),
                                     icon_x[1], 520.0f));
    text_blocks.push_back(make_block("Swords", 20,
                                     glm::vec4(0.82f, 0.86f, 0.92f, 1.0f),
                                     icon_x[2], 520.0f));
    text_blocks.push_back(make_block(
        "Panel, image quads and text share one UI pass.", 18,
        glm::vec4(0.6f, 0.66f, 0.76f, 1.0f), 392.0f, 574.0f));

    if (!text_renderer.updateBlocks(renderer, text_blocks, window_width,
                                    window_height, error)) {
        std::fprintf(stderr, "TextRenderer::updateBlocks failed: %s\n",
                     error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("ui", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw_mesh = [&](const loom::Mesh& mesh,
                                           loom::MaterialHandle material) {
                    command_buffer.bindVertexBuffer(0,
                                                    mesh.vertexBuffer());
                    if (mesh.indexCount() > 0) {
                        command_buffer.bindIndexBuffer(
                            mesh.indexBuffer());
                    }
                    command_buffer.bindMaterial(material,
                                                mesh.vertexLayout());
                    if (mesh.indexCount() > 0) {
                        command_buffer.drawIndexed(
                            static_cast<uint32_t>(mesh.indexCount()));
                    } else {
                        command_buffer.draw(
                            static_cast<uint32_t>(mesh.vertexCount()));
                    }
                };

                draw_mesh(*background_mesh.get(),
                          background_material.view());
                draw_mesh(*solid_mesh.get(), solid_material.view());
                draw_mesh(*forest_mesh.get(), forest_material.view());
                draw_mesh(*mountains_mesh.get(),
                          mountains_material.view());
                draw_mesh(*swords_mesh.get(), swords_material.view());
                text_renderer.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [](const loom::FrameContext&) { return true; });
}
