#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include "../common/PostProcess.h"
#include "../common/SceneGallery.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_POSTFX_GALLERY_SHADER_DIR
#define LOOM_POSTFX_GALLERY_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TEXT_SHADER_DIR
#define LOOM_TEXT_SHADER_DIR "shaders"
#endif

namespace {

enum class Effect {
    Copy,
    Fxaa,
    Msaa,
    Ssao,
    Dof,
    Fog,
    GodRays,
    Bloom,
};

const char* effectName(Effect effect) {
    switch (effect) {
        case Effect::Copy:
            return "copy";
        case Effect::Fxaa:
            return "fxaa";
        case Effect::Msaa:
            return "msaa";
        case Effect::Ssao:
            return "ssao";
        case Effect::Dof:
            return "dof";
        case Effect::Fog:
            return "fog";
        case Effect::GodRays:
            return "godrays";
        case Effect::Bloom:
            return "bloom";
    }
    return "fxaa";
}

bool parseEffect(const std::string& value, Effect& effect) {
    if (value == "copy") {
        effect = Effect::Copy;
        return true;
    }
    if (value == "fxaa") {
        effect = Effect::Fxaa;
        return true;
    }
    if (value == "msaa") {
        effect = Effect::Msaa;
        return true;
    }
    if (value == "ssao") {
        effect = Effect::Ssao;
        return true;
    }
    if (value == "dof") {
        effect = Effect::Dof;
        return true;
    }
    if (value == "fog") {
        effect = Effect::Fog;
        return true;
    }
    if (value == "godrays") {
        effect = Effect::GodRays;
        return true;
    }
    if (value == "bloom") {
        effect = Effect::Bloom;
        return true;
    }
    return false;
}

bool effectFromKey(loom::Key key, Effect& effect) {
    switch (key) {
        case loom::Key::Num1:
            effect = Effect::Copy;
            return true;
        case loom::Key::Num2:
            effect = Effect::Fxaa;
            return true;
        case loom::Key::Num3:
            effect = Effect::Msaa;
            return true;
        case loom::Key::Num4:
            effect = Effect::Ssao;
            return true;
        case loom::Key::Num5:
            effect = Effect::Dof;
            return true;
        case loom::Key::Num6:
            effect = Effect::Fog;
            return true;
        case loom::Key::Num7:
            effect = Effect::GodRays;
            return true;
        case loom::Key::Num8:
            effect = Effect::Bloom;
            return true;
        default:
            return false;
    }
}

std::string shader(const char* name) {
    return std::string(LOOM_POSTFX_GALLERY_SHADER_DIR) + "/" + name;
}

template <typename T>
void setUniform(loom::MaterialOwner& material, uint32_t binding,
                const T& value) {
    if (!material) {
        return;
    }
    const std::span<const T> data(&value, 1);
    (void)material.get()->setUniform(binding, std::as_bytes(data));
}

bool bindTexture(loom::MaterialOwner& material, uint32_t binding,
                 loom::TextureHandle texture) {
    if (!material) {
        return false;
    }
    auto result = material.get()->setTexture(binding, texture);
    if (!result) {
        std::fprintf(stderr,
                     "warning: texture binding %u failed: %s; disabling "
                     "that effect\n",
                     binding, result.error().message.c_str());
        material = loom::MaterialOwner{};
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string initial_effect_name = "fxaa";
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-012.png";

    CLI::App app{"Loom post-process gallery sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--effect", initial_effect_name,
                   "Initial effect: copy, fxaa, msaa, ssao, dof, fog, "
                   "godrays, bloom");
    app.add_option("--texture", texture_path, "Albedo texture path");
    CLI11_PARSE(app, argc, argv);

    Effect requested_effect = Effect::Fxaa;
    if (!parseEffect(initial_effect_name, requested_effect)) {
        std::fprintf(stderr, "unknown effect '%s'; using fxaa\n",
                     initial_effect_name.c_str());
        requested_effect = Effect::Fxaa;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: PostFX Gallery",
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

    auto texture = loom::samples::loadTexture(renderer, texture_path);
    if (!texture) {
        std::fprintf(stderr, "loadTexture failed: %s\n",
                     texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc color_sampler = loom::samples::linearClampSampler();
    loom::SamplerDesc depth_sampler = loom::samples::nearestClampSampler();

    loom::samples::SceneGallery scene(
        renderer, [](const char* name) { return shader(name); });
    if (!scene.initialize(texture->view(), window.width(), window.height())) {
        return 1;
    }

    const auto create_fullscreen_material =
        [&](const char* label, const char* fragment,
            std::vector<loom::UniformBufferDesc> uniforms,
            std::vector<loom::ImageViewDesc> images) {
            auto material = renderer.createMaterial(loom::MaterialDesc{
                .vertex_shader = shader("fullscreen.vert.spv"),
                .fragment_shader = shader(fragment),
                .uniform_buffers = std::move(uniforms),
                .image_views = std::move(images),
                .cull_mode = loom::CullMode::None,
            });
            if (!material) {
                std::fprintf(stderr,
                             "warning: %s material unavailable: %s\n",
                             label, material.error().message.c_str());
                return loom::MaterialOwner{};
            }
            return std::move(*material);
        };

    loom::MaterialOwner copy_material = create_fullscreen_material(
        "copy", "copy.frag.spv", {}, {{0, 1, color_sampler}});
    loom::MaterialOwner fxaa_material = create_fullscreen_material(
        "fxaa", "fxaa.frag.spv", {}, {{0, 1, color_sampler}});
    loom::MaterialOwner msaa_material = create_fullscreen_material(
        "msaa", "resolve.frag.spv", {}, {{0, 1, color_sampler}});
    loom::MaterialOwner ssao_material = create_fullscreen_material(
        "ssao", "ssao.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
         {2, static_cast<uint32_t>(sizeof(glm::mat4))},
         {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, depth_sampler}});
    loom::MaterialOwner ssao_composite_material = create_fullscreen_material(
        "ssao composite", "ssao_composite.frag.spv", {},
        {{0, 1, color_sampler}, {7, 1, color_sampler}});
    loom::MaterialOwner dof_material = create_fullscreen_material(
        "dof", "dof.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, color_sampler}, {7, 1, depth_sampler}});
    loom::MaterialOwner fog_material = create_fullscreen_material(
        "fog", "fog.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
         {2, static_cast<uint32_t>(sizeof(glm::vec4))},
         {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, color_sampler}, {7, 1, depth_sampler}});
    loom::MaterialOwner godrays_material = create_fullscreen_material(
        "godrays", "rays.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, color_sampler}, {7, 1, depth_sampler}});
    loom::MaterialOwner bright_material = create_fullscreen_material(
        "bloom bright", "bright.frag.spv", {},
        {{0, 1, color_sampler}});
    loom::MaterialOwner blur_h_material = create_fullscreen_material(
        "bloom blur h", "blur.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec2))}},
        {{0, 1, color_sampler}});
    loom::MaterialOwner blur_v_material = create_fullscreen_material(
        "bloom blur v", "blur.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec2))}},
        {{0, 1, color_sampler}});
    loom::MaterialOwner bloom_composite_material = create_fullscreen_material(
        "bloom composite", "bloom_composite.frag.spv", {},
        {{0, 1, color_sampler}, {7, 1, color_sampler}});

    auto fullscreen_result =
        loom::samples::createFullscreenMesh(renderer);
    if (!fullscreen_result) {
        std::fprintf(stderr, "createMesh (fullscreen) failed: %s\n",
                     fullscreen_result.error().message.c_str());
        return 1;
    }
    auto fullscreen_mesh = std::move(*fullscreen_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "PostFX Gallery",
            "Test: press 1-8 to switch copy/fxaa/msaa/ssao/dof/fog/godrays/"
            "bloom",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    const auto draw_fullscreen = [&](loom::CommandBuffer& command_buffer,
                                      loom::MaterialHandle material) {
        const loom::Mesh& mesh = *fullscreen_mesh.get();
        command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
        command_buffer.bindIndexBuffer(mesh.indexBuffer());
        command_buffer.bindMaterial(material, mesh.vertexLayout());
        command_buffer.drawIndexed(
            static_cast<uint32_t>(mesh.indexCount()));
    };

    const uint32_t render_width = window.width();
    const uint32_t render_height = window.height();
    constexpr uint32_t kMsaaScale = 2;

    Effect effect = requested_effect;

    loom::TextureHandle scene_color;
    loom::TextureHandle scene_depth;
    loom::TextureHandle msaa_color;
    loom::TextureHandle ao_texture;
    loom::TextureHandle bloom_bright;
    loom::TextureHandle bloom_blur_h;
    loom::TextureHandle bloom_blur_v;

    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        scene_color = builder.createTexture(
            "scene_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        scene_depth = builder.createDepth("scene_depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{scene_depth});
        builder.submitItems();
    });
    renderer.graph().addPass("scene_msaa", [&](loom::PassBuilder& builder) {
        msaa_color = builder.createTexture(
            "msaa_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT,
                              .width = render_width * kMsaaScale,
                              .height = render_height * kMsaaScale});
        const loom::TextureHandle msaa_depth = builder.createDepth(
            "msaa_depth",
            loom::DepthDesc{.format = loom::DepthFormat::D32,
                            .width = render_width * kMsaaScale,
                            .height = render_height * kMsaaScale});
        builder.write(loom::ResourceHandle{msaa_color});
        builder.write(loom::ResourceHandle{msaa_depth});
        builder.submitItems();
    });
    renderer.graph().addPass("ssao", [&](loom::PassBuilder& builder) {
        ao_texture = builder.createTexture(
            "ao", loom::TextureDesc{.format = loom::TextureFormat::R8_UNORM});
        builder.read(loom::ResourceHandle{scene_depth});
        builder.write(loom::ResourceHandle{ao_texture});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (effect == Effect::Ssao && ssao_material) {
                    draw_fullscreen(command_buffer,
                                    ssao_material.view());
                }
            });
    });
    renderer.graph().addPass("bright", [&](loom::PassBuilder& builder) {
        bloom_bright = builder.createTexture(
            "bloom_bright",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.read(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{bloom_bright});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (effect == Effect::Bloom && bright_material) {
                    draw_fullscreen(command_buffer,
                                    bright_material.view());
                }
            });
    });
    renderer.graph().addPass("blur_h", [&](loom::PassBuilder& builder) {
        bloom_blur_h = builder.createTexture(
            "bloom_blur_h",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.read(loom::ResourceHandle{bloom_bright});
        builder.write(loom::ResourceHandle{bloom_blur_h});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (effect == Effect::Bloom && blur_h_material) {
                    draw_fullscreen(command_buffer,
                                    blur_h_material.view());
                }
            });
    });
    renderer.graph().addPass("blur_v", [&](loom::PassBuilder& builder) {
        bloom_blur_v = builder.createTexture(
            "bloom_blur_v",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.read(loom::ResourceHandle{bloom_blur_h});
        builder.write(loom::ResourceHandle{bloom_blur_v});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (effect == Effect::Bloom && blur_v_material) {
                    draw_fullscreen(command_buffer,
                                    blur_v_material.view());
                }
            });
    });
    renderer.graph().addPass("display", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{scene_color});
        builder.read(loom::ResourceHandle{scene_depth});
        builder.read(loom::ResourceHandle{msaa_color});
        builder.read(loom::ResourceHandle{ao_texture});
        builder.read(loom::ResourceHandle{bloom_blur_v});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw_if_available =
                    [&](loom::MaterialHandle material) {
                        if (material) {
                            draw_fullscreen(command_buffer, material);
                        }
                    };
                switch (effect) {
                    case Effect::Copy:
                        draw_if_available(copy_material.view());
                        break;
                    case Effect::Fxaa:
                        draw_if_available(fxaa_material.view());
                        break;
                    case Effect::Msaa:
                        draw_if_available(msaa_material.view());
                        break;
                    case Effect::Ssao:
                        draw_if_available(
                            ssao_composite_material.view());
                        break;
                    case Effect::Dof:
                        draw_if_available(dof_material.view());
                        break;
                    case Effect::Fog:
                        draw_if_available(fog_material.view());
                        break;
                    case Effect::GodRays:
                        draw_if_available(godrays_material.view());
                        break;
                    case Effect::Bloom:
                        draw_if_available(
                            bloom_composite_material.view());
                        break;
                }
                hud.draw(command_buffer);
            });
    });

    (void)bindTexture(copy_material, 0, scene_color);
    (void)bindTexture(fxaa_material, 0, scene_color);
    (void)bindTexture(msaa_material, 0, msaa_color);
    if (bindTexture(ssao_material, 0, scene_depth)) {
        (void)bindTexture(ssao_composite_material, 0, scene_color);
        (void)bindTexture(ssao_composite_material, 7, ao_texture);
    }
    if (bindTexture(dof_material, 0, scene_color)) {
        (void)bindTexture(dof_material, 7, scene_depth);
    }
    if (bindTexture(fog_material, 0, scene_color)) {
        (void)bindTexture(fog_material, 7, scene_depth);
    }
    if (bindTexture(godrays_material, 0, scene_color)) {
        (void)bindTexture(godrays_material, 7, scene_depth);
    }
    if (bindTexture(bright_material, 0, scene_color)) {
        (void)bindTexture(blur_h_material, 0, bloom_bright);
        (void)bindTexture(blur_v_material, 0, bloom_blur_h);
        (void)bindTexture(bloom_composite_material, 0, scene_color);
        (void)bindTexture(bloom_composite_material, 7, bloom_blur_v);
    }

    const auto effectReady = [&](Effect candidate) {
        switch (candidate) {
            case Effect::Copy:
                return static_cast<bool>(copy_material);
            case Effect::Fxaa:
                return static_cast<bool>(fxaa_material);
            case Effect::Msaa:
                return static_cast<bool>(msaa_material);
            case Effect::Ssao:
                return static_cast<bool>(ssao_material) &&
                       static_cast<bool>(ssao_composite_material);
            case Effect::Dof:
                return static_cast<bool>(dof_material);
            case Effect::Fog:
                return static_cast<bool>(fog_material);
            case Effect::GodRays:
                return static_cast<bool>(godrays_material);
            case Effect::Bloom:
                return scene.bloomReady() &&
                       static_cast<bool>(bright_material) &&
                       static_cast<bool>(blur_h_material) &&
                       static_cast<bool>(blur_v_material) &&
                       static_cast<bool>(bloom_composite_material);
        }
        return false;
    };

    const auto firstAvailableEffect = [&]() {
        const std::array<Effect, 8> order = {
            Effect::Copy, Effect::Fxaa, Effect::Msaa, Effect::Dof,
            Effect::Fog,  Effect::GodRays, Effect::Ssao, Effect::Bloom};
        for (Effect candidate : order) {
            if (effectReady(candidate)) {
                return candidate;
            }
        }
        return Effect::Copy;
    };

    if (!effectReady(effect)) {
        const Effect fallback = firstAvailableEffect();
        std::fprintf(stderr,
                     "warning: effect '%s' unavailable; falling back to "
                     "'%s'\n",
                     effectName(effect), effectName(fallback));
        effect = fallback;
    }

    std::printf(
        "effect: %s (1=copy, 2=fxaa, 3=msaa, 4=ssao, 5=dof, 6=fog, "
        "7=godrays, 8=bloom)\n",
        effectName(effect));

    const auto selectEffect = [&](Effect candidate) {
        if (!effectReady(candidate)) {
            std::fprintf(stderr,
                         "effect '%s' unavailable on this device; keeping "
                         "'%s'\n",
                         effectName(candidate), effectName(effect));
            return;
        }
        effect = candidate;
        std::printf("effect: %s\n", effectName(effect));
    };

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            for (loom::Key key :
                 {loom::Key::Num1, loom::Key::Num2, loom::Key::Num3,
                  loom::Key::Num4, loom::Key::Num5, loom::Key::Num6,
                  loom::Key::Num7, loom::Key::Num8}) {
                Effect candidate = effect;
                if (window.keyState(key).pressed &&
                    effectFromKey(key, candidate)) {
                    selectEffect(candidate);
                }
            }

            const float time = context.frameParams().time_seconds;
            const bool bloom_effect = effect == Effect::Bloom;
            scene.update(time, window.width(), window.height(),
                         bloom_effect);

            const loom::Camera& camera = scene.camera();
            const glm::mat4 inverse_projection =
                glm::inverse(camera.projection());
            setUniform(ssao_material, 1, inverse_projection);
            setUniform(ssao_material, 2, camera.projection());
            setUniform(ssao_material, 3,
                       glm::vec4(0.9f, 0.035f, 1.0f, 0.0f));

            const float focus = 9.0f + 5.0f * std::sin(time * 0.25f);
            setUniform(dof_material, 1,
                       glm::vec4(0.1f, 100.0f, focus, 1.4f));

            const glm::mat4 inverse_view_projection =
                glm::inverse(camera.viewProjection());
            setUniform(fog_material, 1, inverse_view_projection);
            setUniform(fog_material, 2,
                       glm::vec4(time, 0.08f, 0.35f, 0.0f));
            setUniform(fog_material, 3,
                       glm::vec4(camera.position(), 1.0f));

            setUniform(godrays_material, 1,
                       glm::vec4(0.82f, 0.20f, 1.0f, 0.62f));

            const glm::vec2 texel_h(
                1.0f / static_cast<float>(window.width()), 0.0f);
            const glm::vec2 texel_v(
                0.0f, 1.0f / static_cast<float>(window.height()));
            setUniform(blur_h_material, 1, texel_h);
            setUniform(blur_v_material, 1, texel_v);

            scene.draw(renderer, bloom_effect, time);

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
