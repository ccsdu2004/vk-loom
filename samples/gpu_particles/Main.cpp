#include <loom/Loom.h>
#include <loom_ext/effex/Particles.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

namespace {

constexpr uint32_t kParticleCount = 4096;

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom gpu_particles sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: GPU Particles",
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
    if (!renderer.capabilities().compute) {
        std::fprintf(stderr, "device has no compute queue\n");
        return 1;
    }

    loom::effex::particles::GpuParticleRendererOptions options;
    options.shader_dir = LOOM_PARTICLE_SHADER_DIR;
    options.max_particles = kParticleCount;
    auto gpu_result =
        loom::effex::particles::GpuParticleRenderer::create(renderer,
                                                            options);
    if (!gpu_result) {
        std::fprintf(stderr, "GpuParticleRenderer::create failed: %s\n",
                     gpu_result.error().message.c_str());
        return 1;
    }
    auto gpu_particles = std::move(*gpu_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "GPU Particles",
            "Test: compute updates 4096 particles; indirect draw consumes them",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    loom::BufferHandle particle_buffer;
    loom::BufferHandle indirect_buffer;
    renderer.graph().clear();
    renderer.graph().addPass("update", [&](loom::PassBuilder& builder) {
        particle_buffer = builder.createBuffer(
            "particles",
            loom::BufferDesc{.size_bytes = kParticleCount * 32u,
                             .usage_flags = 0});
        indirect_buffer = builder.createBuffer(
            "indirect",
            loom::BufferDesc{.size_bytes = 20, .usage_flags = 0});
        builder.readWrite(loom::ResourceHandle{particle_buffer});
        builder.readWrite(loom::ResourceHandle{indirect_buffer});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                gpu_particles.dispatch(command_buffer);
            });
    });
    renderer.graph().addPass("particles", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.read(loom::ResourceHandle{particle_buffer});
        builder.read(loom::ResourceHandle{indirect_buffer});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                gpu_particles.draw(command_buffer);
                hud.draw(command_buffer);
            });
    });

    if (auto bound = gpu_particles.setParticleBuffers(
            particle_buffer, indirect_buffer);
        !bound) {
        std::fprintf(stderr, "setParticleBuffers failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.0f, 10.0f),
                  glm::vec3(0.0f, 1.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.18f * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 10.0f, 4.0f,
                          std::cos(orbit) * 10.0f),
                glm::vec3(0.0f, 1.5f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            (void)gpu_particles.setSimulationParams(
                time, kParticleCount);

            const glm::mat4 view = camera.view();
            const glm::vec3 right(view[0][0], view[0][1], view[0][2]);
            const glm::vec3 up(view[1][0], view[1][1], view[1][2]);
            (void)gpu_particles.setCameraBasis(
                camera.viewProjection(), right, up);

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
