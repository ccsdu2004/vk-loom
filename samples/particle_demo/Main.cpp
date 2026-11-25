#include <loom/Loom.h>
#include <loom_ext/effex/Particles.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

#ifndef LOOM_PARTICLE_DEMO_SHADER_DIR
#define LOOM_PARTICLE_DEMO_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TEXT_SHADER_DIR
#define LOOM_TEXT_SHADER_DIR "shaders"
#endif

namespace {

constexpr uint32_t kMaxParticles = 4096;

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom 3D particle effect demo"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: 3D Particle Effect",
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

    loom::effex::particles::ParticleBuilder builder;
    builder.setRateOverTime(900.0f)
        .setDuration(0.0f)
        .addConePositionInitializer(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                                    0.18f, 0.16f)
        .addConeSpeedInitializer(glm::vec3(0.0f, 1.0f, 0.0f), 2.2f, 4.0f,
                                 28.0f)
        .addRandomRangeLifetimeInitializer(1.2f, 2.8f)
        .addRandomColorInitializer()
        .addGravityAffector(glm::vec3(0.0f, -1.8f, 0.0f))
        .addDragAffector(0.12f)
        .addVortexAffector(glm::vec3(0.0f), glm::vec3(0.15f, 1.0f, 0.1f),
                           0.7f, 4.0f)
        .addTurbulenceAffector(0.6f, 2.2f)
        .addGroundCollisionAffector(-0.12f, 0.25f, 0.8f)
        .addScaleAffector(-0.12f)
        .addAlphaAffector(0.38f)
        .addTorqueAffector(0.8f);

    loom::effex::particles::ParticleRendererOptions renderer_options;
    renderer_options.shader_dir = LOOM_PARTICLE_DEMO_SHADER_DIR;
    renderer_options.max_particles = kMaxParticles;
    renderer_options.blend_mode = loom::BlendMode::Additive;
    renderer_options.sort_mode =
        loom::effex::particles::ParticleSortMode::BackToFront;
    renderer_options.billboard_mode =
        loom::effex::particles::ParticleBillboardMode::Spherical;
    auto effect_result = loom::effex::particles::ParticleEffect::create(
        renderer, builder.build(), renderer_options);
    if (!effect_result) {
        std::fprintf(stderr, "ParticleEffect::create failed: %s\n",
                     effect_result.error().message.c_str());
        return 1;
    }
    auto particle_effect = std::move(*effect_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "3D Particle Effect",
            "Test: 3D billboards from ParticleBuilder emitters/affectors",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    loom::Camera camera;
    renderer.setCamera(&camera);

    renderer.graph().clear();
    renderer.graph().addPass("particles", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                particle_effect.draw(command_buffer);
                hud.draw(command_buffer);
            });
    });

    float last_time = -1.0f;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float delta =
                last_time < 0.0f
                    ? 1.0f / 60.0f
                    : std::clamp(time - last_time, 0.0f, 0.05f);
            last_time = time;

            particle_effect.update(delta);

            const float aspect =
                static_cast<float>(window.width()) /
                static_cast<float>(window.height());
            const float orbit = time * 0.22f;
            camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
            camera.lookAt(glm::vec3(std::sin(orbit) * 6.0f, 2.8f,
                                    std::cos(orbit) * 6.0f),
                          glm::vec3(0.0f, 0.9f, 0.0f),
                          glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view = camera.view();
            const glm::vec3 right(view[0][0], view[0][1], view[0][2]);
            const glm::vec3 up(view[1][0], view[1][1], view[1][2]);

            loom::effex::particles::ParticleRenderParams render_params;
            render_params.view_projection = camera.viewProjection();
            render_params.camera_right = right;
            render_params.camera_up = up;
            render_params.camera_position = camera.position();
            if (auto rendered = particle_effect.render(
                    renderer, render_params);
                !rendered) {
                std::fprintf(stderr, "ParticleEffect::render failed: %s\n",
                             rendered.error().message.c_str());
                return false;
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
