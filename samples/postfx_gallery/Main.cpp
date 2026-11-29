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
    Ssaa,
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
        case Effect::Ssaa:
            return "ssaa";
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
    if (value == "ssaa") {
        effect = Effect::Ssaa;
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
            effect = Effect::Ssaa;
            return true;
        case loom::Key::Num4:
            effect = Effect::Msaa;
            return true;
        case loom::Key::Num5:
            effect = Effect::Ssao;
            return true;
        case loom::Key::Num6:
            effect = Effect::Dof;
            return true;
        case loom::Key::Num7:
            effect = Effect::Fog;
            return true;
        case loom::Key::Num8:
            effect = Effect::GodRays;
            return true;
        case loom::Key::Num9:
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
void setUniform(loom::effex::FullscreenEffect& effect, uint32_t binding,
                const T& value) {
    if (!effect) {
        return;
    }
    (void)effect.setUniform(binding, value);
}

bool bindTexture(loom::effex::FullscreenEffect& effect, uint32_t binding,
                 loom::TextureHandle texture) {
    if (!effect) {
        return false;
    }
    auto result = effect.setTexture(binding, texture);
    if (!result) {
        std::fprintf(stderr,
                     "warning: texture binding %u failed: %s; disabling "
                     "that effect\n",
                     binding, result.error().message.c_str());
        effect = loom::effex::FullscreenEffect{};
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
                   "Initial effect: copy, fxaa, ssaa, msaa, ssao, dof, fog, "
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

    loom::SamplerDesc color_sampler = loom::effex::linearClampSampler();
    loom::SamplerDesc depth_sampler = loom::effex::nearestClampSampler();

    loom::samples::SceneGallery scene(
        renderer, [](const char* name) { return shader(name); });
    if (!scene.initialize(texture->view(), window.width(), window.height())) {
        return 1;
    }

    const auto create_fullscreen_effect =
        [&](const char* label, const char* fragment,
            std::vector<loom::UniformBufferDesc> uniforms,
            std::vector<loom::ImageViewDesc> images) {
            loom::effex::FullscreenEffectDesc desc;
            desc.vertex_shader = shader("fullscreen.vert.spv");
            desc.fragment_shader = shader(fragment);
            desc.uniform_buffers = std::move(uniforms);
            desc.image_views = std::move(images);
            desc.cull_mode = loom::CullMode::None;
            auto effect =
                loom::effex::FullscreenEffect::create(renderer,
                                                       std::move(desc));
            if (!effect) {
                std::fprintf(stderr,
                             "warning: %s effect unavailable: %s\n",
                             label, effect.error().message.c_str());
                return loom::effex::FullscreenEffect{};
            }
            return std::move(*effect);
        };

    loom::effex::FullscreenEffect copy_material = create_fullscreen_effect(
        "copy", "copy.frag.spv", {}, {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect fxaa_material = create_fullscreen_effect(
        "fxaa", "fxaa.frag.spv", {}, {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect ssaa_material = create_fullscreen_effect(
        "ssaa", "resolve.frag.spv", {}, {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect msaa_material = create_fullscreen_effect(
        "msaa", "copy.frag.spv", {}, {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect ssao_material = create_fullscreen_effect(
        "ssao", "ssao.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
         {2, static_cast<uint32_t>(sizeof(glm::mat4))},
         {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, depth_sampler}});
    loom::effex::FullscreenEffect ssao_composite_material =
        create_fullscreen_effect(
            "ssao composite", "ssao_composite.frag.spv", {},
            {{0, 1, color_sampler}, {7, 1, color_sampler}});
    loom::effex::FullscreenEffect dof_material = create_fullscreen_effect(
        "dof", "dof.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, color_sampler}, {7, 1, depth_sampler}});
    loom::effex::FullscreenEffect fog_material = create_fullscreen_effect(
        "fog", "fog.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
         {2, static_cast<uint32_t>(sizeof(glm::vec4))},
         {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        {{0, 1, color_sampler}, {7, 1, depth_sampler}});
    loom::effex::FullscreenEffect godrays_material =
        create_fullscreen_effect(
            "godrays", "rays.frag.spv",
            {{1, static_cast<uint32_t>(sizeof(glm::vec4))}},
            {{0, 1, color_sampler}, {7, 1, depth_sampler}});
    loom::effex::FullscreenEffect bright_material = create_fullscreen_effect(
        "bloom bright", "bright.frag.spv", {},
        {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect blur_h_material = create_fullscreen_effect(
        "bloom blur h", "blur.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec2))}},
        {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect blur_v_material = create_fullscreen_effect(
        "bloom blur v", "blur.frag.spv",
        {{1, static_cast<uint32_t>(sizeof(glm::vec2))}},
        {{0, 1, color_sampler}});
    loom::effex::FullscreenEffect bloom_composite_material =
        create_fullscreen_effect(
            "bloom composite", "bloom_composite.frag.spv", {},
            {{0, 1, color_sampler}, {7, 1, color_sampler}});

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "PostFX Gallery",
            "Test: press 1-9 to switch copy/fxaa/ssaa/msaa/ssao/dof/fog/"
            "godrays/bloom",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    const uint32_t render_width = window.width();
    const uint32_t render_height = window.height();
    constexpr uint32_t kSsaaScale = 2;

    Effect effect = requested_effect;

    loom::TextureHandle scene_color;
    loom::TextureHandle scene_depth;
    loom::TextureHandle ssaa_color;
    loom::TextureHandle msaa_color;
    loom::TextureHandle msaa_resolved;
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
    renderer.graph().addPass("scene_ssaa", [&](loom::PassBuilder& builder) {
        ssaa_color = builder.createTexture(
            "ssaa_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT,
                              .width = render_width * kSsaaScale,
                              .height = render_height * kSsaaScale});
        const loom::TextureHandle ssaa_depth = builder.createDepth(
            "ssaa_depth",
            loom::DepthDesc{.format = loom::DepthFormat::D32,
                            .width = render_width * kSsaaScale,
                            .height = render_height * kSsaaScale});
        builder.write(loom::ResourceHandle{ssaa_color});
        builder.write(loom::ResourceHandle{ssaa_depth});
        builder.submitItems();
    });
    renderer.graph().addPass("scene_msaa", [&](loom::PassBuilder& builder) {
        msaa_color = builder.createTexture(
            "msaa_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT,
                              .sample_count = 4});
        const loom::TextureHandle msaa_depth = builder.createDepth(
            "msaa_depth",
            loom::DepthDesc{.format = loom::DepthFormat::D32,
                            .sample_count = 4});
        msaa_resolved = builder.createTexture(
            "msaa_resolved",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.write(loom::ResourceHandle{msaa_color});
        builder.write(loom::ResourceHandle{msaa_depth});
        builder.resolve(loom::ResourceHandle{msaa_color},
                        loom::ResourceHandle{msaa_resolved});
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
                    ssao_material.draw(command_buffer);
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
                    bright_material.draw(command_buffer);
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
                    blur_h_material.draw(command_buffer);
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
                    blur_v_material.draw(command_buffer);
                }
            });
    });
    renderer.graph().addPass("display", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{scene_color});
        builder.read(loom::ResourceHandle{scene_depth});
        builder.read(loom::ResourceHandle{ssaa_color});
        builder.read(loom::ResourceHandle{msaa_resolved});
        builder.read(loom::ResourceHandle{ao_texture});
        builder.read(loom::ResourceHandle{bloom_blur_v});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw_if_available =
                    [&](const loom::effex::FullscreenEffect& effect) {
                        if (effect) {
                            effect.draw(command_buffer);
                        }
                    };
                switch (effect) {
                    case Effect::Copy:
                        draw_if_available(copy_material);
                        break;
                    case Effect::Fxaa:
                        draw_if_available(fxaa_material);
                        break;
                    case Effect::Ssaa:
                        draw_if_available(ssaa_material);
                        break;
                    case Effect::Msaa:
                        draw_if_available(msaa_material);
                        break;
                    case Effect::Ssao:
                        draw_if_available(
                            ssao_composite_material);
                        break;
                    case Effect::Dof:
                        draw_if_available(dof_material);
                        break;
                    case Effect::Fog:
                        draw_if_available(fog_material);
                        break;
                    case Effect::GodRays:
                        draw_if_available(godrays_material);
                        break;
                    case Effect::Bloom:
                        draw_if_available(
                            bloom_composite_material);
                        break;
                }
                hud.draw(command_buffer);
            });
    });

    // Pass indices in declaration order. Only the passes needed by the current
    // effect are enabled each frame; disabled passes keep their resources but
    // are skipped by the render graph.
    constexpr uint32_t kScenePass = 0;
    constexpr uint32_t kSsaaPass = 1;
    constexpr uint32_t kMsaaPass = 2;
    constexpr uint32_t kSsaoPass = 3;
    constexpr uint32_t kBrightPass = 4;
    constexpr uint32_t kBlurHorizontalPass = 5;
    constexpr uint32_t kBlurVerticalPass = 6;

    (void)bindTexture(copy_material, 0, scene_color);
    (void)bindTexture(fxaa_material, 0, scene_color);
    (void)bindTexture(ssaa_material, 0, ssaa_color);
    (void)bindTexture(msaa_material, 0, msaa_resolved);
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
            case Effect::Ssaa:
                return static_cast<bool>(ssaa_material);
            case Effect::Msaa:
                return static_cast<bool>(msaa_material) &&
                       renderer.capabilities().dynamic_rendering &&
                       renderer.capabilities().max_sample_count >= 4;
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
        const std::array<Effect, 9> order = {
            Effect::Copy, Effect::Fxaa,  Effect::Ssaa, Effect::Msaa,
            Effect::Dof,  Effect::Fog,   Effect::GodRays,
            Effect::Ssao, Effect::Bloom};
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
        "effect: %s (1=copy, 2=fxaa, 3=ssaa, 4=msaa, 5=ssao, 6=dof, "
        "7=fog, 8=godrays, 9=bloom)\n",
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
                  loom::Key::Num7, loom::Key::Num8, loom::Key::Num9}) {
                Effect candidate = effect;
                if (window.keyState(key).pressed &&
                    effectFromKey(key, candidate)) {
                    selectEffect(candidate);
                }
            }

            const float time = context.frameParams().time_seconds;
            const bool bloom_effect = effect == Effect::Bloom;
            const bool ssaa_effect = effect == Effect::Ssaa;
            const bool msaa_effect = effect == Effect::Msaa;
            const bool ssao_effect = effect == Effect::Ssao;
            renderer.graph().setPassEnabled(kScenePass,
                                            !ssaa_effect && !msaa_effect);
            renderer.graph().setPassEnabled(kSsaaPass, ssaa_effect);
            renderer.graph().setPassEnabled(kMsaaPass, msaa_effect);
            renderer.graph().setPassEnabled(kSsaoPass, ssao_effect);
            renderer.graph().setPassEnabled(kBrightPass, bloom_effect);
            renderer.graph().setPassEnabled(kBlurHorizontalPass, bloom_effect);
            renderer.graph().setPassEnabled(kBlurVerticalPass, bloom_effect);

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
