#include <loom/Loom.h>
#include <loom/policy/SubmitPolicy.h>
#include <loom_ext/geometry/Primitives.h>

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
#include <string_view>
#include <utility>
#include <vector>

#ifndef LOOM_TEXT_DEMO_SHADER_DIR
#define LOOM_TEXT_DEMO_SHADER_DIR "shaders"
#endif

namespace {

enum class DemoMode {
    Styles,
    Layout,
    Sdf,
    ThreeD,
};

const char* modeName(DemoMode mode) {
    switch (mode) {
        case DemoMode::Styles:
            return "styles";
        case DemoMode::Layout:
            return "layout";
        case DemoMode::Sdf:
            return "sdf";
        case DemoMode::ThreeD:
            return "3d";
    }
    return "styles";
}

bool parseMode(const std::string& name, DemoMode& mode) {
    if (name == "styles") {
        mode = DemoMode::Styles;
        return true;
    }
    if (name == "layout") {
        mode = DemoMode::Layout;
        return true;
    }
    if (name == "sdf") {
        mode = DemoMode::Sdf;
        return true;
    }
    if (name == "3d") {
        mode = DemoMode::ThreeD;
        return true;
    }
    return false;
}

std::string encodeUtf8(uint32_t codepoint) {
    std::string out;
    if (codepoint < 0x80) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return out;
}

std::vector<std::string> wrapText(const loom::samples::FontAtlas& atlas,
                                  int size, std::string_view text,
                                  float max_width) {
    std::vector<std::string> lines;
    std::string current;
    float current_width = 0.0f;

    const auto glyph_advance = [&](uint32_t codepoint) {
        const loom::samples::Glyph* glyph = atlas.glyph(size, codepoint);
        return glyph == nullptr ? 0.0f
                                : static_cast<float>(glyph->advance);
    };

    const auto flush = [&]() {
        if (!current.empty()) {
            lines.push_back(current);
            current.clear();
            current_width = 0.0f;
        }
    };

    const auto append_word = [&](const std::vector<uint32_t>& word) {
        if (word.empty()) {
            return;
        }
        float word_width = 0.0f;
        for (uint32_t codepoint : word) {
            word_width += glyph_advance(codepoint);
        }

        if (!current.empty()) {
            const float space_width = glyph_advance(' ');
            if (current_width + space_width + word_width > max_width) {
                flush();
            } else {
                current.push_back(' ');
                current_width += space_width;
            }
        }

        if (word_width > max_width) {
            for (uint32_t codepoint : word) {
                const float advance = glyph_advance(codepoint);
                if (!current.empty() &&
                    current_width + advance > max_width) {
                    flush();
                }
                current += encodeUtf8(codepoint);
                current_width += advance;
            }
            return;
        }

        for (uint32_t codepoint : word) {
            current += encodeUtf8(codepoint);
        }
        current_width += word_width;
    };

    std::vector<uint32_t> word;
    for (uint32_t codepoint : loom::samples::decodeUtf8(text)) {
        if (codepoint == '\n') {
            append_word(word);
            word.clear();
            flush();
        } else if (codepoint == ' ' || codepoint == '\t') {
            append_word(word);
            word.clear();
        } else {
            word.push_back(codepoint);
        }
    }
    append_word(word);
    flush();
    return lines;
}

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

    std::vector<uint32_t> codepoints = loom::samples::decodeUtf8(text);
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
            const float y1 = y0 - static_cast<float>(glyph->height) * scale;
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            vertices.push_back({{x0, y0, 0.0f}, glyph->uv0});
            vertices.push_back(
                {{x1, y0, 0.0f}, {glyph->uv1.x, glyph->uv0.y}});
            vertices.push_back({{x1, y1, 0.0f}, glyph->uv1});
            vertices.push_back(
                {{x0, y1, 0.0f}, {glyph->uv0.x, glyph->uv1.y}});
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
        std::string(LOOM_DATA_DIR) + "/fonts/SourceHanSans-Regular.otf";
    std::string mode_name = "styles";
    std::string title = "Loom + FreeType";
    int title_size = 64;
    CLI::App app{"Loom merged text demo sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name,
                   "Initial mode: styles, layout, sdf, or 3d")
        ->check(CLI::IsMember({"styles", "layout", "sdf", "3d"}));
    app.add_option("--font", font_path, "Path to a .ttf/.otf font");
    app.add_option("--text", title, "Styles mode title text (UTF-8)");
    app.add_option("--size", title_size, "Styles mode title glyph pixel size")
        ->check(CLI::PositiveNumber);
    CLI11_PARSE(app, argc, argv);

    DemoMode mode = DemoMode::Styles;
    if (!parseMode(mode_name, mode)) {
        std::fprintf(stderr, "invalid mode '%s'\n", mode_name.c_str());
        return 1;
    }

    using loom::samples::FontAtlas;
    using loom::samples::FontAtlasOptions;
    using loom::samples::GlyphRenderMode;
    using loom::samples::TextBlock;
    using loom::samples::TextLayoutOptions;
    using loom::samples::TextLine;
    using loom::samples::TextRenderer;
    using loom::samples::TextRendererOptions;
    using loom::samples::TextStyle;

    const std::string layout_title = "Text Layout";
    const std::string layout_subtitle =
        "UTF-8 · 自动换行 · 左 / 右对齐";
    const std::string layout_left_text =
        "Loom 的文本布局基于 FreeType 字形图集。示例按像素宽度自动换行，"
        "支持中英文混排，并保持 UTF-8 字符边界。每一行都通过字形 advance "
        "计算宽度，换行后仍可继续使用颜色、粗体与下划线样式。";
    const std::string layout_right_text =
        "Right-aligned text uses the same wrapped lines. Each block owns its "
        "own alignment and draw range, while all blocks share one atlas, one "
        "material and one vertex buffer. Resize the window to see the wrap "
        "width and column margins update every frame.";
    const std::string layout_footer =
        "Left column: wrapped left-aligned text    Right column: wrapped "
        "right-aligned text";

    const std::string sdf_text =
        "SDF Text\n"
        "FreeType signed distance field\n"
        "清晰缩放 · 轮廓 · 填充\n"
        "SDF glyphs stay sharp at large sizes";

    const std::string billboard_text = "Loom 3D";
    const std::string left_3d_text = "World Space";
    const std::string right_3d_text = "Billboard";

    const std::vector<TextLine> style_lines = {
        {title,
         TextStyle{title_size, glm::vec4(0.95f, 0.96f, 1.0f, 1.0f), true,
                   false, false, false}},
        {"中文文字渲染",
         TextStyle{48, glm::vec4(1.0f, 0.58f, 0.22f, 1.0f), false, false,
                   false, false}},
        {"Underline style",
         TextStyle{36, glm::vec4(0.38f, 0.82f, 1.0f, 1.0f), false, false,
                   true, false}},
        {"Strikethrough style",
         TextStyle{36, glm::vec4(0.48f, 1.0f, 0.58f, 1.0f), false, false,
                   false, true}},
        {"Bold + italic style",
         TextStyle{32, glm::vec4(1.0f, 0.55f, 0.78f, 1.0f), true, true,
                   false, false}},
    };

    std::string bitmap_preload;
    for (const TextLine& line : style_lines) {
        bitmap_preload += line.text;
        bitmap_preload += '\n';
    }
    bitmap_preload += layout_title + "\n" + layout_subtitle + "\n" +
                      layout_left_text + "\n" + layout_right_text + "\n" +
                      layout_footer + "\n" + billboard_text + "\n" +
                      left_3d_text + "\n" + right_3d_text;

    std::vector<int> bitmap_sizes = {20, 22, 24, 26, 32, 36,
                                     40, 48, 64, title_size};
    std::sort(bitmap_sizes.begin(), bitmap_sizes.end());
    bitmap_sizes.erase(
        std::unique(bitmap_sizes.begin(), bitmap_sizes.end()),
        bitmap_sizes.end());

    const std::vector<int> sdf_sizes = {36, 48, 96};

    FontAtlas bitmap_atlas;
    FontAtlasOptions bitmap_atlas_options;
    bitmap_atlas_options.sizes = bitmap_sizes;
    bitmap_atlas_options.sample_text = bitmap_preload;
    bitmap_atlas_options.render_mode = GlyphRenderMode::Bitmap;
    bitmap_atlas_options.preload_ascii = true;
    auto bitmap_atlas_result =
        FontAtlas::load(font_path, bitmap_atlas_options);
    if (!bitmap_atlas_result) {
        std::fprintf(stderr, "%s\n",
                     bitmap_atlas_result.error().message.c_str());
        return 1;
    }
    bitmap_atlas = std::move(*bitmap_atlas_result);

    FontAtlas sdf_atlas;
    FontAtlasOptions sdf_atlas_options;
    sdf_atlas_options.sizes = sdf_sizes;
    sdf_atlas_options.sample_text = sdf_text;
    sdf_atlas_options.render_mode = GlyphRenderMode::Sdf;
    sdf_atlas_options.preload_ascii = false;
    auto sdf_atlas_result = FontAtlas::load(font_path, sdf_atlas_options);
    if (!sdf_atlas_result) {
        std::fprintf(stderr, "%s\n",
                     sdf_atlas_result.error().message.c_str());
        return 1;
    }
    sdf_atlas = std::move(*sdf_atlas_result);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Text Demo",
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

    TextRenderer bitmap_renderer;
    TextRendererOptions bitmap_renderer_options;
    bitmap_renderer_options.shader_dir = LOOM_TEXT_DEMO_SHADER_DIR;
    auto bitmap_renderer_result =
        TextRenderer::create(renderer, bitmap_atlas, bitmap_renderer_options);
    if (!bitmap_renderer_result) {
        std::fprintf(stderr, "TextRenderer::create failed: %s\n",
                     bitmap_renderer_result.error().message.c_str());
        return 1;
    }
    bitmap_renderer = std::move(*bitmap_renderer_result);

    TextRenderer sdf_renderer;
    TextRendererOptions sdf_renderer_options;
    sdf_renderer_options.shader_dir = LOOM_TEXT_DEMO_SHADER_DIR;
    sdf_renderer_options.fragment_shader = "text_sdf.frag.spv";
    auto sdf_renderer_result =
        TextRenderer::create(renderer, sdf_atlas, sdf_renderer_options);
    if (!sdf_renderer_result) {
        std::fprintf(stderr, "TextRenderer::create (SDF) failed: %s\n",
                     sdf_renderer_result.error().message.c_str());
        return 1;
    }
    sdf_renderer = std::move(*sdf_renderer_result);

    loom::TextureDesc atlas_desc;
    atlas_desc.format = loom::TextureFormat::R8_UNORM;
    atlas_desc.width = bitmap_atlas.width();
    atlas_desc.height = bitmap_atlas.height();
    auto texture_result = renderer.createTexture(
        atlas_desc, std::span<const std::byte>(bitmap_atlas.pixels()));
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
                std::string(LOOM_TEXT_DEMO_SHADER_DIR) + "/text3d.vert.spv",
            .fragment_shader =
                std::string(LOOM_TEXT_DEMO_SHADER_DIR) + "/text3d.frag.spv",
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

    auto billboard_material =
        create_text_material(glm::vec4(0.95f, 0.97f, 1.0f, 1.0f));
    auto left_material =
        create_text_material(glm::vec4(0.4f, 0.85f, 1.0f, 1.0f));
    auto right_material =
        create_text_material(glm::vec4(1.0f, 0.66f, 0.3f, 1.0f));
    if (!billboard_material || !left_material || !right_material) {
        return 1;
    }

    auto cube_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXT_DEMO_SHADER_DIR) + "/cube.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXT_DEMO_SHADER_DIR) + "/cube.frag.spv",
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

    auto cube_mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    auto billboard_mesh_result = renderer.createMesh(
        buildTextMesh(bitmap_atlas, billboard_text, 64, 0.012f));
    auto left_mesh_result = renderer.createMesh(
        buildTextMesh(bitmap_atlas, left_3d_text, 48, 0.01f));
    auto right_mesh_result = renderer.createMesh(
        buildTextMesh(bitmap_atlas, right_3d_text, 48, 0.01f));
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

    renderer.graph().clear();
    renderer.graph().addPass("main", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (mode == DemoMode::Styles ||
                    mode == DemoMode::Layout) {
                    bitmap_renderer.draw(command_buffer);
                } else if (mode == DemoMode::Sdf) {
                    sdf_renderer.draw(command_buffer);
                }
            });
    });

    std::printf("mode: %s (1=styles, 2=layout, 3=sdf, 4=3d)\n",
                modeName(mode));

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const auto request_mode = [&](DemoMode next) {
                if (next != mode) {
                    mode = next;
                    std::printf("mode: %s\n", modeName(mode));
                }
            };
            if (window.keyState(loom::Key::Num1).pressed) {
                request_mode(DemoMode::Styles);
            }
            if (window.keyState(loom::Key::Num2).pressed) {
                request_mode(DemoMode::Layout);
            }
            if (window.keyState(loom::Key::Num3).pressed) {
                request_mode(DemoMode::Sdf);
            }
            if (window.keyState(loom::Key::Num4).pressed) {
                request_mode(DemoMode::ThreeD);
            }

            switch (mode) {
                case DemoMode::Styles: {
                    std::vector<TextLine> frame_lines = style_lines;
                    frame_lines.push_back(
                        {"Frame " + std::to_string(context.frameIndex()),
                         TextStyle{24, glm::vec4(0.62f, 0.68f, 0.78f, 1.0f),
                                   false, false, false, false}});
                    if (auto updated = bitmap_renderer.update(
                            renderer, bitmap_atlas, frame_lines,
                            window.width(), window.height());
                        !updated) {
                        std::fprintf(stderr,
                                     "TextRenderer::update failed: %s\n",
                                     updated.error().message.c_str());
                        return false;
                    }
                    break;
                }
                case DemoMode::Layout: {
                    const float margin = 70.0f;
                    const float column_gap = 56.0f;
                    const float column_width = std::max(
                        220.0f,
                        (static_cast<float>(window.width()) -
                         margin * 2.0f - column_gap) *
                            0.5f);

                    const auto make_block =
                        [&](std::vector<std::string> wrapped, int size,
                            glm::vec4 color, TextLayoutOptions layout) {
                            TextBlock block;
                            block.layout = layout;
                            for (std::string& line : wrapped) {
                                block.lines.push_back(
                                    {std::move(line),
                                     TextStyle{size, color}});
                            }
                            return block;
                        };

                    std::vector<TextBlock> blocks;

                    TextLayoutOptions title_layout;
                    title_layout.align = TextLayoutOptions::Align::Center;
                    title_layout.y = 42.0f;
                    title_layout.center_vertically = false;
                    blocks.push_back(make_block(
                        {layout_title}, 40,
                        glm::vec4(0.95f, 0.97f, 1.0f, 1.0f),
                        title_layout));

                    TextLayoutOptions subtitle_layout;
                    subtitle_layout.align =
                        TextLayoutOptions::Align::Center;
                    subtitle_layout.y = 104.0f;
                    subtitle_layout.center_vertically = false;
                    blocks.push_back(make_block(
                        {layout_subtitle}, 26,
                        glm::vec4(0.45f, 0.85f, 1.0f, 1.0f),
                        subtitle_layout));

                    TextLayoutOptions left_layout;
                    left_layout.align = TextLayoutOptions::Align::Left;
                    left_layout.x = margin;
                    left_layout.y = 168.0f;
                    left_layout.center_vertically = false;
                    blocks.push_back(make_block(
                        wrapText(bitmap_atlas, 22, layout_left_text,
                                 column_width),
                        22, glm::vec4(0.82f, 0.85f, 0.9f, 1.0f),
                        left_layout));

                    TextLayoutOptions right_layout;
                    right_layout.align = TextLayoutOptions::Align::Right;
                    right_layout.x = margin;
                    right_layout.y = 168.0f;
                    right_layout.center_vertically = false;
                    blocks.push_back(make_block(
                        wrapText(bitmap_atlas, 22, layout_right_text,
                                 column_width),
                        22, glm::vec4(1.0f, 0.68f, 0.35f, 1.0f),
                        right_layout));

                    TextLayoutOptions footer_layout;
                    footer_layout.align = TextLayoutOptions::Align::Center;
                    footer_layout.y =
                        static_cast<float>(window.height()) - 64.0f;
                    footer_layout.center_vertically = false;
                    blocks.push_back(make_block(
                        {layout_footer}, 20,
                        glm::vec4(0.6f, 0.66f, 0.76f, 1.0f),
                        footer_layout));

                    if (auto updated = bitmap_renderer.updateBlocks(
                            renderer, bitmap_atlas, blocks, window.width(),
                            window.height());
                        !updated) {
                        std::fprintf(
                            stderr,
                            "TextRenderer::updateBlocks failed: %s\n",
                            updated.error().message.c_str());
                        return false;
                    }
                    break;
                }
                case DemoMode::Sdf: {
                    const std::vector<TextLine> sdf_lines = {
                        {"SDF Text",
                         TextStyle{96,
                                   glm::vec4(0.96f, 0.97f, 1.0f, 1.0f), true}},
                        {"FreeType signed distance field",
                         TextStyle{36,
                                   glm::vec4(0.45f, 0.85f, 1.0f, 1.0f)}},
                        {"清晰缩放 · 轮廓 · 填充",
                         TextStyle{48,
                                   glm::vec4(1.0f, 0.66f, 0.3f, 1.0f)}},
                        {"SDF glyphs stay sharp at large sizes",
                         TextStyle{36,
                                   glm::vec4(0.8f, 0.84f, 0.92f, 1.0f)}},
                    };
                    if (auto updated = sdf_renderer.update(
                            renderer, sdf_atlas, sdf_lines, window.width(),
                            window.height());
                        !updated) {
                        std::fprintf(stderr,
                                     "TextRenderer::update (SDF) failed: "
                                     "%s\n",
                                     updated.error().message.c_str());
                        return false;
                    }
                    break;
                }
                case DemoMode::ThreeD: {
                    const float time = context.frameParams().time_seconds;
                    const float orbit = 0.22f * std::sin(time * 0.25f);
                    camera.setPerspective(
                        45.0f,
                        static_cast<float>(window.width()) /
                            static_cast<float>(window.height()),
                        0.1f, 100.0f);
                    camera.lookAt(
                        glm::vec3(std::sin(orbit) * 7.5f, 2.4f,
                                  std::cos(orbit) * 7.5f),
                        glm::vec3(0.0f, 0.8f, 0.0f),
                        glm::vec3(0.0f, 1.0f, 0.0f));

                    const glm::mat4 view_projection =
                        camera.viewProjection();
                    const std::span<const glm::mat4> view_projection_span(
                        &view_projection, 1);
                    const auto update_material =
                        [&](loom::MaterialHandle material) {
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
                    cube_world =
                        glm::scale(cube_world, glm::vec3(1.3f));
                    renderer.draw(cube_mesh, cube_material, cube_world);

                    glm::mat4 billboard = glm::inverse(camera.view());
                    billboard[3] =
                        glm::vec4(0.0f, 0.8f, 1.5f, 1.0f);
                    renderer.draw(billboard_mesh, billboard_material,
                                  billboard);

                    glm::mat4 left_world = glm::translate(
                        glm::mat4(1.0f), glm::vec3(-2.4f, 0.1f, 0.3f));
                    left_world = glm::rotate(left_world, -0.55f,
                                             glm::vec3(0.0f, 1.0f, 0.0f));
                    renderer.draw(left_mesh, left_material, left_world);

                    glm::mat4 right_world = glm::translate(
                        glm::mat4(1.0f), glm::vec3(2.4f, 0.1f, 0.3f));
                    right_world = glm::rotate(
                        right_world, 0.55f, glm::vec3(0.0f, 1.0f, 0.0f));
                    renderer.draw(right_mesh, right_material, right_world);
                    break;
                }
            }
            return true;
        });
}
