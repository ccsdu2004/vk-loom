#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/effex/Effects.h>
#include <loom_ext/effex/Particles.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/text/Text.h>
#include <loom_ext/ui/UiRenderTarget.h>
#include <loom_ext/ui/UiText.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/FullscreenPasses.h"
#include "../common/Passes.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_SHOWCASE_SHADER_DIR
#define LOOM_SHOWCASE_SHADER_DIR "shaders"
#endif
#ifndef LOOM_POSTFX_SHADER_DIR
#define LOOM_POSTFX_SHADER_DIR "shaders"
#endif

namespace {

struct ShowcaseUniforms {
    glm::mat4 model{1.0f};
    glm::mat4 view_projection{1.0f};
    glm::mat4 light_view_projection{1.0f};
    glm::vec4 base_color{0.6f, 0.6f, 0.6f, 1.0f};
    glm::vec4 light_position{5.0f, 7.0f, 5.0f, 1.0f};
    glm::vec4 light_direction{0.0f, 0.0f, -1.0f, 0.0f};
    glm::vec4 light_color{1.0f, 0.82f, 0.62f, 1.0f};
    glm::vec4 params{0.94f, 0.88f, 3.4f, 0.0f};
};

std::string shader(const char* name) {
    return std::string(LOOM_SHOWCASE_SHADER_DIR) + "/" + name;
}

std::string postfxShader(const char* name) {
    return std::string(LOOM_POSTFX_SHADER_DIR) + "/" + name;
}

loom::SamplerDesc shadowSampler() {
    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Nearest;
    sampler.mag_filter = loom::FilterMode::Nearest;
    sampler.mipmap_mode = loom::MipmapMode::Nearest;
    sampler.address_u = loom::AddressMode::ClampToEdge;
    sampler.address_v = loom::AddressMode::ClampToEdge;
    return sampler;
}

loom::MaterialOwner makeMaterial(loom::Renderer& renderer,
                                 const ShowcaseUniforms& uniforms,
                                 bool shadow_map) {
    auto created = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader("showcase.vert.spv"),
        .fragment_shader = shader("showcase.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(ShowcaseUniforms))}},
        .image_views = shadow_map ? std::vector<loom::ImageViewDesc>{{0, 1, shadowSampler()}}
                                  : std::vector<loom::ImageViewDesc>{},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!created) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     created.error().message.c_str());
        return {};
    }
    const std::span<const ShowcaseUniforms> data(&uniforms, 1);
    if (!created->get()->setUniform(1, std::as_bytes(data))) {
        std::fprintf(stderr, "setUniform(showcase) failed\n");
        return {};
    }
    return std::move(*created);
}

struct TextVertex3D {
    glm::vec3 position;
    glm::vec2 uv;
};

loom::MeshData buildTextMesh(const loom::text::FontAtlas& atlas,
                             const std::string& text, int size,
                             float scale) {
    const auto* metrics = atlas.metrics(size);
    if (metrics == nullptr) return {};
    const auto codepoints = loom::text::decodeUtf8(text);
    float width = 0.0f;
    for (uint32_t cp : codepoints) {
        if (const auto* glyph = atlas.glyph(size, cp)) {
            width += static_cast<float>(glyph->advance) * scale;
        }
    }
    float pen = -width * 0.5f;
    const float baseline =
        -static_cast<float>(metrics->ascender) * scale * 0.5f;
    std::vector<TextVertex3D> vertices;
    std::vector<uint32_t> indices;
    for (uint32_t cp : codepoints) {
        const auto* glyph = atlas.glyph(size, cp);
        if (glyph == nullptr) continue;
        if (glyph->width > 0 && glyph->height > 0) {
            const float x0 = pen + static_cast<float>(glyph->bearing_x) * scale;
            const float x1 = x0 + static_cast<float>(glyph->width) * scale;
            const float y0 = baseline + static_cast<float>(glyph->bearing_y) * scale;
            const float y1 = y0 - static_cast<float>(glyph->height) * scale;
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            vertices.push_back({{x0, y0, 0.0f}, glyph->uv0});
            vertices.push_back({{x1, y0, 0.0f}, {glyph->uv1.x, glyph->uv0.y}});
            vertices.push_back({{x1, y1, 0.0f}, glyph->uv1});
            vertices.push_back({{x0, y1, 0.0f}, {glyph->uv0.x, glyph->uv1.y}});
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

struct SparkColorInitializer : loom::effex::particles::ParticleInitializer {
    void initialize(loom::effex::particles::Particle& particle) override {
        const float seed = std::fmod(std::abs(particle.position.x * 31.7f +
                                              particle.position.z * 17.3f),
                                     1.0f);
        glm::vec4 color;
        if (seed < 0.55f) {
            color = glm::vec4(0.90f, 0.95f, 1.0f, 1.0f);
        } else if (seed < 0.82f) {
            color = glm::vec4(0.58f, 0.78f, 1.0f, 0.9f);
        } else {
            color = glm::vec4(0.75f, 0.92f, 1.0f, 0.9f);
        }
        particle.color = particle.start_color = color;
    }
};

struct GroundKillAffector : loom::effex::particles::ParticleAffector {
    void update(loom::effex::particles::Particle& particle,
                float delta_seconds) override {
        (void)delta_seconds;
        if (particle.position.y <= 0.06f) {
            particle.position.y = 0.06f;
            particle.velocity = glm::vec3(0.0f);
            particle.color.a *= 0.78f;
            particle.scale *= 0.86f;
            if (particle.color.a < 0.02f) {
                particle.active = false;
            }
        }
    }
};

struct ScaleInitializer : loom::effex::particles::ParticleInitializer {
    void initialize(loom::effex::particles::Particle& particle) override {
        const float seed = std::fmod(particle.position.x * 12.9898f +
                                         particle.position.z * 78.233f,
                                     6.2831853f);
        const float t = 0.5f + 0.5f * std::sin(seed);
        particle.scale = particle.start_scale = 0.030f + 0.035f * t;
    }
};

loom::MaterialOwner makeShadowMaterial(loom::Renderer& renderer,
                                       const ShowcaseUniforms& uniforms) {
    auto created = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader("showcase_shadow.vert.spv"),
        .fragment_shader = shader("showcase_shadow.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(ShowcaseUniforms))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!created) return {};
    const std::span<const ShowcaseUniforms> data(&uniforms, 1);
    if (!created->get()->setUniform(1, std::as_bytes(data))) return {};
    return std::move(*created);
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/../samples/model_viewer/assets/dragon.obj";
    std::string aa_mode = "fxaa";
    CLI::App app{"Loom cinematic showcase"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--model", model_path, "Hero OBJ model");
    app.add_option("--aa", aa_mode, "Anti-aliasing: fxaa or off");
    CLI11_PARSE(app, argc, argv);

    bool use_fxaa = true;
    if (aa_mode == "off") {
        use_fxaa = false;
    } else if (aa_mode != "fxaa") {
        std::fprintf(stderr, "unknown --aa '%s'; using fxaa\n",
                     aa_mode.c_str());
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Showcase",
        .width = 1280,
        .height = 720,
        .resizable = true,
    });
    if (!window_result) {
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result =
        loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) {
        return 1;
    }
    auto renderer = std::move(*renderer_result);
    auto atlas_result = loom::text::FontAtlas::load(
        std::string(LOOM_DATA_DIR) + "/fonts/arial.ttf",
        loom::text::FontAtlasOptions{.sizes = {18, 64},
                                     .sample_text = "DRAGON"});
    if (!atlas_result) return 1;
    auto atlas = std::move(*atlas_result);
    loom::ui::UiRenderTarget ui_overlay(renderer);
    loom::ui::UiText ui_text(renderer, atlas);
    if (!ui_overlay.valid() || !ui_text.valid()) return 1;
    std::string fps_label = "FPS: --";

    const auto draw_overlay = [&](loom::CommandBuffer& cb) {
        ui_overlay.begin(window.width(), window.height());
        ui_overlay.fillRect({{12.0f, 12.0f}, {270.0f, 136.0f}},
                           loom::ui::Color{8, 12, 20, 200}, 10.0f);
        loom::ui::TextDrawCommand command;
        command.text = fps_label +
            "\nSpotlight PBR\nPCF Shadows + Bloom\nDynamic Lights"
            "\nSnow + Impact Sparks";
        command.rect = {{24.0f, 22.0f}, {250.0f, 116.0f}};
        command.style.size = 18;
        command.style.color = loom::ui::Color{190, 220, 255, 255};
        ui_text.draw(ui_overlay, command);
        ui_overlay.end(cb);
    };


    loom::Camera camera;
    camera.setPerspective(42.0f,
                          static_cast<float>(window.width()) / window.height(),
                          0.1f, 80.0f);
    camera.lookAt(glm::vec3(5.2f, 3.4f, 7.2f), glm::vec3(0.0f, 1.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto imported = loom::importObj(model_path, loom::ObjImportOptions{});
    if (!imported) {
        std::fprintf(stderr, "importObj failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }
    loom::MeshData dragon_data = std::move(*imported);
    const glm::vec3 bounds_min = dragon_data.local_bounds.min;
    const glm::vec3 bounds_max = dragon_data.local_bounds.max;
    const glm::vec3 center = (bounds_min + bounds_max) * 0.5f;
    const glm::vec3 extent = bounds_max - bounds_min;
    const float max_extent = std::max({extent.x, extent.y, extent.z, 0.001f});
    const float dragon_scale = 3.0f / max_extent;
    auto dragon_mesh_result = renderer.createMesh(std::move(dragon_data));
    if (!dragon_mesh_result) {
        return 1;
    }
    auto dragon_mesh = std::move(*dragon_mesh_result);

    auto text_mesh_result =
        renderer.createMesh(buildTextMesh(atlas, "DRAGON", 64, 0.0065f));
    if (!text_mesh_result) return 1;
    auto text_mesh = std::move(*text_mesh_result);
    loom::TextureDesc atlas_desc;
    atlas_desc.format = loom::TextureFormat::R8_UNORM;
    atlas_desc.width = atlas.width();
    atlas_desc.height = atlas.height();
    auto atlas_texture_result = renderer.createTexture(
        atlas_desc, std::span<const std::byte>(atlas.pixels()));
    if (!atlas_texture_result) return 1;
    auto atlas_texture = std::move(*atlas_texture_result);

    auto pedestal_mesh_result = renderer.createMesh(std::move(
        *loom::geometry::makeCylinder(loom::geometry::CylinderOptions{
            .radius = 2.4f,
            .height = 0.7f,
            .segments = 64,
            .caps = true,
            .with_normals = true,
            .with_texcoords = false})));
    auto ground_mesh_result = renderer.createMesh(std::move(
        *loom::geometry::makePlane(loom::geometry::PlaneOptions{
            .width = 60.0f,
            .depth = 60.0f,
            .segments_x = 1,
            .segments_z = 1,
            .with_normals = true,
            .with_texcoords = false})));
    if (!pedestal_mesh_result || !ground_mesh_result) {
        return 1;
    }
    auto pedestal_mesh = std::move(*pedestal_mesh_result);
    auto ground_mesh = std::move(*ground_mesh_result);

    const glm::mat4 view_projection = camera.viewProjection();
    const glm::vec3 light_position(5.5f, 7.5f, 5.0f);
    const glm::vec3 light_target(0.0f, 1.4f, 0.0f);
    const glm::vec3 light_direction =
        glm::normalize(light_target - light_position);
    const glm::mat4 light_view =
        glm::lookAt(light_position, light_target, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 light_projection = glm::perspectiveZO(
        glm::radians(48.0f), 1.0f, 0.1f, 40.0f);
    const glm::mat4 light_view_projection = light_projection * light_view;

    ShowcaseUniforms dragon_uniforms;
    dragon_uniforms.view_projection = view_projection;
    dragon_uniforms.light_view_projection = light_view_projection;
    dragon_uniforms.model =
        glm::scale(glm::mat4(1.0f), glm::vec3(dragon_scale)) *
        glm::translate(glm::mat4(1.0f),
                       glm::vec3(-center.x, -bounds_min.y, -center.z));
    dragon_uniforms.base_color = glm::vec4(0.22f, 0.12f, 0.055f, 1.0f);
    dragon_uniforms.light_position = glm::vec4(light_position, 1.0f);
    dragon_uniforms.light_direction = glm::vec4(light_direction, 0.0f);
    dragon_uniforms.params = glm::vec4(
        std::cos(glm::radians(13.0f)), std::cos(glm::radians(24.0f)),
        1.8f, 0.0f);

    ShowcaseUniforms pedestal_uniforms = dragon_uniforms;
    pedestal_uniforms.model =
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.35f, 0.0f));
    pedestal_uniforms.base_color = glm::vec4(0.09f, 0.10f, 0.13f, 1.0f);

    ShowcaseUniforms ground_uniforms = dragon_uniforms;
    ground_uniforms.model =
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.70f, 0.0f));
    ground_uniforms.base_color = glm::vec4(0.045f, 0.055f, 0.075f, 1.0f);
    ground_uniforms.params.z = 1.4f;
    ground_uniforms.params.w = 4.0f;

    auto dragon_material = makeMaterial(renderer, dragon_uniforms, true);
    auto pedestal_material = makeMaterial(renderer, pedestal_uniforms, true);
    auto ground_material = makeMaterial(renderer, ground_uniforms, true);
    auto dragon_shadow_material = makeShadowMaterial(renderer, dragon_uniforms);
    auto pedestal_shadow_material =
        makeShadowMaterial(renderer, pedestal_uniforms);
    if (!dragon_material || !pedestal_material || !ground_material ||
        !dragon_shadow_material || !pedestal_shadow_material) {
        return 1;
    }

    const glm::mat4 dragon_base_model = dragon_uniforms.model;
    const auto upload = [](loom::MaterialOwner& material,
                           const ShowcaseUniforms& uniforms) {
        if (!material) return;
        const std::span<const ShowcaseUniforms> data(&uniforms, 1);
        (void)material.get()->setUniform(1, std::as_bytes(data));
    };
    const auto update_scene = [&](float time) {
        const glm::vec3 light_pos(std::sin(time * 0.55f) * 6.0f, 7.5f,
                                  std::cos(time * 0.55f) * 6.0f);
        const glm::vec3 light_target(0.0f, 1.4f, 0.0f);
        const glm::vec3 light_dir = glm::normalize(light_target - light_pos);
        const glm::mat4 light_view =
            glm::lookAt(light_pos, light_target, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 light_vp = glm::perspectiveZO(
            glm::radians(48.0f), 1.0f, 0.1f, 40.0f) * light_view;
        const glm::vec4 light_color(
            1.0f, 0.78f + 0.06f * std::sin(time * 0.7f),
            0.55f + 0.10f * std::cos(time * 0.9f), 1.0f);
        dragon_uniforms.model =
            glm::rotate(glm::mat4(1.0f), time * 0.45f,
                        glm::vec3(0.0f, 1.0f, 0.0f)) * dragon_base_model;
        dragon_uniforms.light_position = glm::vec4(light_pos, 1.0f);
        dragon_uniforms.light_direction = glm::vec4(light_dir, 0.0f);
        dragon_uniforms.light_view_projection = light_vp;
        dragon_uniforms.light_color = light_color;
        pedestal_uniforms.light_position = dragon_uniforms.light_position;
        pedestal_uniforms.light_direction = dragon_uniforms.light_direction;
        pedestal_uniforms.light_view_projection = light_vp;
        pedestal_uniforms.light_color = light_color;
        ground_uniforms = dragon_uniforms;
        ground_uniforms.model = glm::mat4(1.0f);
        ground_uniforms.base_color = glm::vec4(0.045f, 0.055f, 0.075f, 1.0f);
        ground_uniforms.params.z = 1.4f;
    ground_uniforms.params.w = 4.0f;
        upload(dragon_material, dragon_uniforms);
        upload(pedestal_material, pedestal_uniforms);
        upload(ground_material, ground_uniforms);
        upload(dragon_shadow_material, dragon_uniforms);
        upload(pedestal_shadow_material, pedestal_uniforms);
    };
    loom::SamplerDesc text_sampler;
    text_sampler.min_filter = loom::FilterMode::Linear;
    text_sampler.mag_filter = loom::FilterMode::Linear;
    text_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    text_sampler.address_u = loom::AddressMode::ClampToEdge;
    text_sampler.address_v = loom::AddressMode::ClampToEdge;
    auto text_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = postfxShader("text3d.vert.spv"),
        .fragment_shader = postfxShader("text3d.frag.spv"),
        .uniform_buffers = {{1, sizeof(glm::mat4)},
                            {2, sizeof(glm::mat4)},
                            {3, sizeof(glm::vec4)}},
        .image_views = {{0, 1, text_sampler}},
        .requires_depth = true,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!text_material_result) return 1;
    auto text_material = std::move(*text_material_result);
    const std::span<const glm::mat4> text_vp(&view_projection, 1);
    text_material.get()->setUniform(2, std::as_bytes(text_vp));
    const glm::vec4 text_tint(0.72f, 0.90f, 1.0f, 1.0f);
    const std::span<const glm::vec4> text_tint_span(&text_tint, 1);
    text_material.get()->setUniform(3, std::as_bytes(text_tint_span));
    text_material.get()->setTexture(0, atlas_texture.view());
    const glm::vec3 text_pos(0.0f, 0.25f, 2.55f);
    const glm::vec3 text_camera(5.2f, 3.4f, 7.2f);
    const glm::mat4 text_world = glm::inverse(glm::lookAt(
        text_pos, text_camera, glm::vec3(0.0f, 1.0f, 0.0f)));
    const std::span<const glm::mat4> text_world_span(&text_world, 1);
    text_material.get()->setUniform(1, std::as_bytes(text_world_span));

    const loom::SamplerDesc color_sampler = loom::effex::linearClampSampler();
    const auto create_effect = [&](const char* fragment,
                                   std::vector<loom::UniformBufferDesc> uniforms,
                                   std::vector<loom::ImageViewDesc> views) {
        auto created = loom::effex::FullscreenEffect::create(
            renderer, loom::effex::FullscreenEffectDesc{
                          .vertex_shader = postfxShader("fullscreen.vert.spv"),
                          .fragment_shader = postfxShader(fragment),
                          .uniform_buffers = std::move(uniforms),
                          .image_views = std::move(views)});
        if (!created) {
            std::fprintf(stderr, "FullscreenEffect creation failed: %s\n",
                         created.error().message.c_str());
            return loom::effex::FullscreenEffect{};
        }
        return std::move(*created);
    };
    auto bright = create_effect("bright.frag.spv", {},
                                {{0, 1, color_sampler}});
    auto blur_h = create_effect("blur.frag.spv",
                                {{1, sizeof(glm::vec2)}},
                                {{0, 1, color_sampler}});
    auto blur_v = create_effect("blur.frag.spv",
                                {{1, sizeof(glm::vec2)}},
                                {{0, 1, color_sampler}});
    auto composite_result = loom::effex::FullscreenEffect::create(
        renderer, loom::effex::FullscreenEffectDesc{
                      .vertex_shader = postfxShader("fullscreen.vert.spv"),
                      .fragment_shader = shader("showcase_composite.frag.spv"),
                      .image_views = {{0, 1, color_sampler},
                                      {7, 1, color_sampler}}});
    if (!composite_result) {
        return 1;
    }
    auto composite = std::move(*composite_result);
    auto fxaa = use_fxaa
                    ? create_effect("fxaa.frag.spv", {},
                                    {{0, 1, color_sampler}})
                    : loom::effex::FullscreenEffect{};
    if (use_fxaa && !fxaa) {
        return 1;
    }
    auto background_result = loom::effex::FullscreenEffect::create(
        renderer, loom::effex::FullscreenEffectDesc{
                      .vertex_shader = postfxShader("fullscreen.vert.spv"),
                      .fragment_shader = shader("showcase_background.frag.spv")});
    if (!background_result) return 1;
    auto background = std::move(*background_result);
    if (!bright || !blur_h || !blur_v || !composite) {
        return 1;
    }

    loom::effex::particles::ParticleBuilder particle_builder;
    particle_builder.setRateOverTime(110.0f)
        .setDuration(0.0f)
        .addCylinderPositionInitializer(glm::vec3(0.0f, 4.2f, 0.0f),
                                        glm::vec3(0.0f, 1.0f, 0.0f), 5.0f, 1.0f)
        .addConeSpeedInitializer(glm::vec3(0.0f, -1.0f, 0.0f), 0.65f, 0.0f, 18.0f)
        .addRandomRangeLifetimeInitializer(5.0f, 8.0f)
        .addGradientColorInitializer(glm::vec4(1.0f, 0.78f, 0.28f, 1.0f),
                                     glm::vec4(1.0f, 0.20f, 0.04f, 0.0f))
        .addGravityAffector(glm::vec3(0.0f, -0.08f, 0.0f))
        .addDragAffector(0.35f)
        .addTurbulenceAffector(0.18f, 0.9f)
        .addAlphaAffector(0.12f);

    auto particle_image = loom::importTexture(
        std::string(LOOM_DATA_DIR) + "/images/particle.png");
    if (!particle_image) return 1;
    auto sprite_result = renderer.createTexture(
        particle_image->desc,
        std::span<const std::byte>(particle_image->pixels));
    if (!sprite_result) return 1;
    auto particle_sprite = std::move(*sprite_result);

    loom::effex::particles::ParticleRendererOptions particle_options;
    particle_options.shader_dir = LOOM_SHOWCASE_SHADER_DIR;
    particle_options.fragment_shader = "spark.frag.spv";
    particle_options.texture = particle_sprite.view();
    particle_options.max_particles = 1024;
    particle_options.blend_mode = loom::BlendMode::AlphaBlend;
    particle_options.billboard_mode =
        loom::effex::particles::ParticleBillboardMode::Spherical;
    auto particle_system = particle_builder.build();
    particle_system.addInitializer(std::make_shared<ScaleInitializer>());
    particle_system.addInitializer(std::make_shared<SparkColorInitializer>());
    particle_system.addAffector(std::make_shared<GroundKillAffector>());
    auto particle_result = loom::effex::particles::ParticleEffect::create(
        renderer, std::move(particle_system), particle_options);
    if (!particle_result) {
        std::fprintf(stderr, "ParticleEffect::create failed: %s\n",
                     particle_result.error().message.c_str());
        return 1;
    }
    auto particles = std::move(*particle_result);

    loom::effex::particles::ParticleBuilder impact_builder;
    impact_builder.setRateOverTime(0.0f)
        .setDuration(0.0f)
        .addDiscPositionInitializer(glm::vec3(0.0f, 0.08f, 0.0f),
                                    glm::vec3(0.0f, 1.0f, 0.0f), 0.9f)
        .addConeSpeedInitializer(glm::vec3(0.0f, 1.0f, 0.0f), 2.6f, 0.0f,
                                 62.0f)
        .addRandomRangeLifetimeInitializer(1.0f, 2.0f)
        .addGradientColorInitializer(glm::vec4(1.0f, 0.9f, 0.45f, 1.0f),
                                     glm::vec4(1.0f, 0.18f, 0.03f, 0.0f))
        .addGravityAffector(glm::vec3(0.0f, -2.8f, 0.0f))
        .addDragAffector(0.9f)
        .addAlphaAffector(1.6f);
    auto impact_options = particle_options;
    impact_options.max_particles = 512;
    impact_options.blend_mode = loom::BlendMode::Additive;
    auto impact_system = impact_builder.build();
    impact_system.addInitializer(std::make_shared<ScaleInitializer>());
    auto impact_result = loom::effex::particles::ParticleEffect::create(
        renderer, std::move(impact_system), impact_options);
    if (!impact_result) {
        std::fprintf(stderr, "Impact ParticleEffect::create failed: %s\n",
                     impact_result.error().message.c_str());
        return 1;
    }
    auto impact_particles = std::move(*impact_result);


    renderer.graph().clear();

    const loom::samples::CallbackPassResult shadow_pass =
        loom::samples::addCallbackPass(
            renderer.graph(),
            loom::samples::CallbackPassDesc{
                .name = "shadow",
                .depth_desc = loom::DepthDesc{.format = loom::DepthFormat::D32,
                                              .width = 2048,
                                              .height = 2048},
                .create_depth = true,
                .callback = [&](loom::CommandBuffer& cb,
                                const loom::FrameParams&) {
                    cb.bindVertexBuffer(
                        0, pedestal_mesh.get()->vertexBuffer());
                    cb.bindIndexBuffer(pedestal_mesh.get()->indexBuffer());
                    cb.bindMaterial(pedestal_shadow_material.view(),
                                    pedestal_mesh.get()->vertexLayout());
                    cb.drawIndexed(pedestal_mesh.get()->indexCount());
                    cb.bindVertexBuffer(0, dragon_mesh.get()->vertexBuffer());
                    cb.bindIndexBuffer(dragon_mesh.get()->indexBuffer());
                    cb.bindMaterial(dragon_shadow_material.view(),
                                    dragon_mesh.get()->vertexLayout());
                    cb.drawIndexed(dragon_mesh.get()->indexCount());
                },
            });
    const loom::TextureHandle shadow_map = shadow_pass.depth;

    const auto draw_scene = [&](loom::CommandBuffer& cb) {
        cb.bindVertexBuffer(0, ground_mesh.get()->vertexBuffer());
        cb.bindIndexBuffer(ground_mesh.get()->indexBuffer());
        cb.bindMaterial(ground_material.view(), ground_mesh.get()->vertexLayout());
        cb.drawIndexed(ground_mesh.get()->indexCount());
        cb.bindVertexBuffer(0, pedestal_mesh.get()->vertexBuffer());
        cb.bindIndexBuffer(pedestal_mesh.get()->indexBuffer());
        cb.bindMaterial(pedestal_material.view(), pedestal_mesh.get()->vertexLayout());
        cb.drawIndexed(pedestal_mesh.get()->indexCount());
        cb.bindVertexBuffer(0, dragon_mesh.get()->vertexBuffer());
        cb.bindIndexBuffer(dragon_mesh.get()->indexBuffer());
        cb.bindMaterial(dragon_material.view(), dragon_mesh.get()->vertexLayout());
        cb.drawIndexed(dragon_mesh.get()->indexCount());
        particles.draw(cb);
    };

    const loom::TextureHandle scene_color =
        loom::samples::addFullscreenPass(
            renderer.graph(),
            loom::samples::FullscreenPassDesc{
                .name = "background",
                .effect = &background,
                .write_desc = loom::TextureDesc{
                    .format = loom::TextureFormat::RGBA16_FLOAT,
                    .width = window.width(),
                    .height = window.height()},
            });

    const loom::samples::CallbackPassResult scene_pass =
        loom::samples::addCallbackPass(
            renderer.graph(),
            loom::samples::CallbackPassDesc{
                .name = "scene",
                .color = scene_color,
                .depth_desc = loom::DepthDesc{},
                .create_depth = true,
                .reads = {scene_color, shadow_map},
                .color_load_op = loom::LoadOp::Load,
                .depth_load_op = loom::LoadOp::Clear,
                .callback = [&](loom::CommandBuffer& cb,
                                const loom::FrameParams&) {
                    draw_scene(cb);
                },
            });
    (void)scene_pass;

    const loom::TextureDesc bloom_desc{
        .format = loom::TextureFormat::RGBA16_FLOAT,
        .width = window.width(),
        .height = window.height()};

    const loom::TextureHandle bloom_bright =
        loom::samples::addFullscreenPass(
            renderer.graph(),
            loom::samples::FullscreenPassDesc{
                .name = "bright",
                .effect = &bright,
                .reads = {scene_color},
                .write_desc = bloom_desc,
                .prepare = [&](loom::effex::FullscreenEffect& effect) {
                    effect.setTexture(0, scene_color);
                },
            });

    const loom::TextureHandle bloom_blur_h =
        loom::samples::addFullscreenPass(
            renderer.graph(),
            loom::samples::FullscreenPassDesc{
                .name = "blur_h",
                .effect = &blur_h,
                .reads = {bloom_bright},
                .write_desc = bloom_desc,
                .prepare = [&](loom::effex::FullscreenEffect& effect) {
                    effect.setTexture(0, bloom_bright);
                    effect.setUniform(
                        1, glm::vec2(1.0f / window.width(), 0.0f));
                },
            });

    const loom::TextureHandle bloom_blur_v =
        loom::samples::addFullscreenPass(
            renderer.graph(),
            loom::samples::FullscreenPassDesc{
                .name = "blur_v",
                .effect = &blur_v,
                .reads = {bloom_blur_h},
                .write_desc = bloom_desc,
                .prepare = [&](loom::effex::FullscreenEffect& effect) {
                    effect.setTexture(0, bloom_blur_h);
                    effect.setUniform(
                        1, glm::vec2(0.0f, 1.0f / window.height()));
                },
            });

    if (use_fxaa) {
        const loom::TextureHandle ldr_color =
            loom::samples::addFullscreenPass(
                renderer.graph(),
                loom::samples::FullscreenPassDesc{
                    .name = "composite",
                    .effect = &composite,
                    .reads = {scene_color, bloom_blur_v},
                    .write_desc = loom::TextureDesc{
                        .format = loom::TextureFormat::RGBA8_SRGB},
                    .prepare = [&](loom::effex::FullscreenEffect& effect) {
                        effect.setTexture(0, scene_color);
                        effect.setTexture(7, bloom_blur_v);
                    },
                });
        loom::samples::addFullscreenPass(
            renderer.graph(),
            loom::samples::FullscreenPassDesc{
                .name = "present",
                .effect = &fxaa,
                .reads = {ldr_color},
                .write_swapchain = true,
                .prepare = [&](loom::effex::FullscreenEffect& effect) {
                    effect.setTexture(0, ldr_color);
                },
                .after_draw = [&](loom::CommandBuffer& cb) {
                    draw_overlay(cb);
                },
            });
    } else {
        loom::samples::addFullscreenPass(
            renderer.graph(),
            loom::samples::FullscreenPassDesc{
                .name = "composite",
                .effect = &composite,
                .reads = {scene_color, bloom_blur_v},
                .write_swapchain = true,
                .prepare = [&](loom::effex::FullscreenEffect& effect) {
                    effect.setTexture(0, scene_color);
                    effect.setTexture(7, bloom_blur_v);
                },
                .after_draw = [&](loom::CommandBuffer& cb) {
                    draw_overlay(cb);
                },
            });
    }

    dragon_material.get()->setTexture(0, shadow_map);
    pedestal_material.get()->setTexture(0, shadow_map);
    ground_material.get()->setTexture(0, shadow_map);
    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float now = static_cast<float>(context.frameParams().time_seconds);
            static float last_time = 0.0f;
            static float accumulated = 0.0f;
            static int frames_seen = 0;
            accumulated += now - last_time;
            last_time = now;
            ++frames_seen;
            static float particle_last = 0.0f;
            const float particle_delta =
                particle_last <= 0.0f ? (1.0f / 60.0f)
                                      : std::clamp(now - particle_last, 0.0f, 0.05f);
            particle_last = now;
            update_scene(now);
            particles.update(particle_delta);
            impact_particles.update(particle_delta);
            static float impact_timer = 0.0f;
            impact_timer += particle_delta;
            if (impact_timer >= 0.75f) {
                impact_timer = 0.0f;
                impact_particles.system().emitOnce(18);
            }
            loom::effex::particles::ParticleRenderParams particle_params;
            particle_params.view_projection = view_projection;
            const glm::mat4 view = camera.view();
            particle_params.camera_right = glm::vec3(view[0][0], view[0][1], view[0][2]);
            particle_params.camera_up = glm::vec3(view[1][0], view[1][1], view[1][2]);
            particle_params.camera_position = glm::vec3(5.2f, 3.4f, 7.2f);
            (void)particles.render(renderer, particle_params);
            (void)impact_particles.render(renderer, particle_params);
            if (accumulated >= 0.25f) {
                const int fps = static_cast<int>(frames_seen / accumulated + 0.5f);
                char label[32];
                std::snprintf(label, sizeof(label), "FPS: %d", fps);
                fps_label = label;
                accumulated = 0.0f;
                frames_seen = 0;
            }
            return true;
        });
}
