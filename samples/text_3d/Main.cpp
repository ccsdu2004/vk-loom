#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom/policy/SubmitPolicy.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FreeTypeText.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct TextVertex3D {
    glm::vec3 position;
    glm::vec2 uv;
};

loom::MeshData buildTextMesh(const loom::samples::FontAtlas& atlas,
                             const std::string& text, int size,
                             float scale) {
    using loom::samples::Glyph;

    const loom::samples::FontMetrics* metrics = atlas.metrics(size);
    if (metrics == nullptr) {
        return {};
    }

    std::vector<uint32_t> codepoints =
        loom::samples::decodeUtf8(text);
    float width = 0.0f;
    for (uint32_t codepoint : codepoints) {
        if (const Glyph* glyph = atlas.glyph(size, codepoint)) {
            width += static_cast<float>(glyph->advance) * scale;
        }
    }

    float pen = -width * 0.5f;
    const float baseline =
        -static_cast<float>(metrics->ascender) * scale * 0.5f;

    std::vector<TextVertex3D> vertices;
    std::vector<uint32_t> indices;
    for (uint32_t codepoint : codepoints) {
        const Glyph* glyph = atlas.glyph(size, codepoint);
        if (glyph == nullptr) {
            continue;
        }
        if (glyph->width > 0 && glyph->height > 0) {
            const float x0 =
                pen + static_cast<float>(glyph->bearing_x) * scale;
            const float x1 = x0 + static_cast<float>(glyph->width) * scale;
            const float y0 =
                baseline + static_cast<float>(glyph->bearing_y) * scale;
            const float y1 =
                y0 - static_cast<float>(glyph->height) * scale;
            const uint32_t base =
                static_cast<uint32_t>(vertices.size());
            vertices.push_back({{x0, y0, 0.0f}, glyph->uv0});
            vertices.push_back({{x1, y0, 0.0f},
                                {glyph->uv1.x, glyph->uv0.y}});
            vertices.push_back({{x1, y1, 0.0f}, glyph->uv1});
            vertices.push_back({{x0, y1, 0.0f},
                                {glyph->uv0.x, glyph->uv1.y}});
            const uint32_t quad[6] = {base, base + 1, base + 2,
                                      base, base + 2, base + 3};
            indices.insert(indices.end(), quad, quad + 6);
        }
        pen += static_cast<float>(glyph->advance) * scale;
    }

    const loom::VertexLayout layout{
        .stride = static_cast<uint32_t>(sizeof(TextVertex3D)),
        .attributes = {
            {0, loom::VertexFormat::FLOAT3,
             static_cast<uint32_t>(offsetof(TextVertex3D, position))},
            {1, loom::VertexFormat::FLOAT2,
             static_cast<uint32_t>(offsetof(TextVertex3D, uv))},
        },
    };
    return loom::mesh_data::fromInterleavedIndexed(
        std::span<const TextVertex3D>(vertices),
        std::span<const uint32_t>(indices), layout);
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string font_path =
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf";
    CLI::App app{"Loom text_3d sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    CLI11_PARSE(app, argc, argv);

    using loom::samples::FontAtlas;
    using loom::samples::GlyphRenderMode;

    const std::string billboard_text = "Loom 3D";
    const std::string left_text = "World Space";
    const std::string right_text = "Billboard";
    const std::vector<int> sizes = {48, 64};

    FontAtlas atlas;
    std::string error;
    if (!atlas.load(font_path, std::span<const int>(sizes),
                    billboard_text + "\n" + left_text + "\n" + right_text,
                    error, GlyphRenderMode::Bitmap, false)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: 3D Text",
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

    auto submit_policy =
        renderer.setSubmitPolicy(loom::createImmediateSubmitPolicy());
    if (!submit_policy) {
        std::fprintf(stderr, "setSubmitPolicy failed: %s\n",
                     submit_policy.error().message.c_str());
        return 1;
    }

    loom::TextureDesc atlas_desc;
    atlas_desc.format = loom::TextureFormat::R8_UNORM;
    atlas_desc.width = atlas.width();
    atlas_desc.height = atlas.height();
    auto texture_result = renderer.createTexture(
        atlas_desc, std::span<const std::byte>(atlas.pixels()));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto atlas_texture = std::move(*texture_result);

    loom::SamplerDesc text_sampler;
    text_sampler.min_filter = loom::FilterMode::Linear;
    text_sampler.mag_filter = loom::FilterMode::Linear;
    text_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    text_sampler.address_u = loom::AddressMode::ClampToEdge;
    text_sampler.address_v = loom::AddressMode::ClampToEdge;

    const auto create_text_material = [&](glm::vec4 color) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_TEXT3D_SHADER_DIR) + "/text3d.vert.spv",
            .fragment_shader =
                std::string(LOOM_TEXT3D_SHADER_DIR) + "/text3d.frag.spv",
            .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, text_sampler}},
            .requires_depth = true,
            .depth_write = false,
            .blend_mode = loom::BlendMode::AlphaBlend,
            .cull_mode = loom::CullMode::None,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial (text) failed: %s\n",
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)created->get()->setTexture(0, atlas_texture.view());
        const std::span<const glm::vec4> tint(&color, 1);
        (void)created->get()->setUniform(3, std::as_bytes(tint));
        return std::move(*created);
    };

    auto billboard_material = create_text_material(
        glm::vec4(0.95f, 0.97f, 1.0f, 1.0f));
    auto left_material = create_text_material(
        glm::vec4(0.4f, 0.85f, 1.0f, 1.0f));
    auto right_material = create_text_material(
        glm::vec4(1.0f, 0.66f, 0.3f, 1.0f));
    if (!billboard_material || !left_material || !right_material) {
        return 1;
    }

    auto cube_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXT3D_SHADER_DIR) + "/cube.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXT3D_SHADER_DIR) + "/cube.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!cube_material_result) {
        std::fprintf(stderr, "createMaterial (cube) failed: %s\n",
                     cube_material_result.error().message.c_str());
        return 1;
    }
    auto cube_material = std::move(*cube_material_result);

    auto cube_mesh_result = renderer.createMesh(loom::geometry::cube());
    auto billboard_mesh_result = renderer.createMesh(
        buildTextMesh(atlas, billboard_text, 64, 0.012f));
    auto left_mesh_result =
        renderer.createMesh(buildTextMesh(atlas, left_text, 48, 0.01f));
    auto right_mesh_result =
        renderer.createMesh(buildTextMesh(atlas, right_text, 48, 0.01f));
    if (!cube_mesh_result || !billboard_mesh_result || !left_mesh_result ||
        !right_mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto cube_mesh = std::move(*cube_mesh_result);
    auto billboard_mesh = std::move(*billboard_mesh_result);
    auto left_mesh = std::move(*left_mesh_result);
    auto right_mesh = std::move(*right_mesh_result);

    loom::Camera camera;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.22f * std::sin(time * 0.25f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 7.5f, 2.4f,
                          std::cos(orbit) * 7.5f),
                glm::vec3(0.0f, 0.8f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            const auto update_material = [&](loom::MaterialHandle material) {
                (void)material.get()->setUniform(
                    2, std::as_bytes(view_projection_span));
            };

            update_material(cube_material.view());
            update_material(billboard_material.view());
            update_material(left_material.view());
            update_material(right_material.view());

            glm::mat4 cube_world = glm::rotate(
                glm::mat4(1.0f), time * 0.5f,
                glm::vec3(0.3f, 1.0f, 0.2f));
            cube_world = glm::scale(cube_world, glm::vec3(1.3f));
            renderer.draw(cube_mesh, cube_material, cube_world);

            glm::mat4 billboard = glm::inverse(camera.view());
            billboard[3] = glm::vec4(0.0f, 0.8f, 1.5f, 1.0f);
            renderer.draw(billboard_mesh, billboard_material, billboard);

            glm::mat4 left_world =
                glm::translate(glm::mat4(1.0f), glm::vec3(-2.4f, 0.1f, 0.3f));
            left_world = glm::rotate(left_world, -0.55f,
                                     glm::vec3(0.0f, 1.0f, 0.0f));
            renderer.draw(left_mesh, left_material, left_world);

            glm::mat4 right_world =
                glm::translate(glm::mat4(1.0f), glm::vec3(2.4f, 0.1f, 0.3f));
            right_world = glm::rotate(right_world, 0.55f,
                                      glm::vec3(0.0f, 1.0f, 0.0f));
            renderer.draw(right_mesh, right_material, right_world);
            return true;
        });
}
