#include <loom/Loom.h>
#include <loom_ext/effex/Particles.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_PARTICLE_DEMO_SHADER_DIR
#define LOOM_PARTICLE_DEMO_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TEXT_SHADER_DIR
#define LOOM_TEXT_SHADER_DIR "shaders"
#endif

namespace {

constexpr uint32_t kMaxParticles = 4096;

struct ParticleVertex {
    glm::vec3 position;
    glm::vec2 uv;
    glm::vec4 color;
};

std::string shader(const char* name) {
    return std::string(LOOM_PARTICLE_DEMO_SHADER_DIR) + "/" + name;
}

void appendBillboard(std::vector<ParticleVertex>& vertices,
                     const loom::effex::particles::Particle& particle,
                     glm::vec3 camera_right, glm::vec3 camera_up) {
    const float cosine = std::cos(particle.rotation);
    const float sine = std::sin(particle.rotation);
    const glm::vec3 right = camera_right * cosine + camera_up * sine;
    const glm::vec3 up = camera_up * cosine - camera_right * sine;
    const float half_size = particle.scale * 0.5f;
    const glm::vec3 center = particle.position;
    const glm::vec3 p0 = center - right * half_size - up * half_size;
    const glm::vec3 p1 = center + right * half_size - up * half_size;
    const glm::vec3 p2 = center + right * half_size + up * half_size;
    const glm::vec3 p3 = center - right * half_size + up * half_size;

    const glm::vec2 uv0(0.0f, 0.0f);
    const glm::vec2 uv1(1.0f, 0.0f);
    const glm::vec2 uv2(1.0f, 1.0f);
    const glm::vec2 uv3(0.0f, 1.0f);
    const glm::vec4 color = particle.color;

    vertices.push_back({p0, uv0, color});
    vertices.push_back({p1, uv1, color});
    vertices.push_back({p2, uv2, color});
    vertices.push_back({p0, uv0, color});
    vertices.push_back({p2, uv2, color});
    vertices.push_back({p3, uv3, color});
}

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

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader("particle.vert.spv"),
        .fragment_shader = shader("particle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .depth_write = false,
        .blend_mode = loom::BlendMode::Additive,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    auto buffer_result = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = kMaxParticles * 6 * sizeof(ParticleVertex)});
    if (!buffer_result) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     buffer_result.error().message.c_str());
        return 1;
    }
    auto buffer = std::move(*buffer_result);

    loom::effex::particles::ParticleBuilder builder;
    builder.setRateOverTime(900.0f)
        .setDuration(0.0f)
        .addBoxPositionInitializer(glm::vec3(-0.12f, 0.0f, -0.12f),
                                   glm::vec3(0.12f, 0.08f, 0.12f))
        .addConeSpeedInitializer(2.2f, 4.0f, 28.0f)
        .addRandomRangeLifetimeInitializer(1.2f, 2.8f)
        .addRandomColorInitializer()
        .addGravityAffector(glm::vec3(0.0f, -1.8f, 0.0f))
        .addVortexAffector(glm::vec3(0.0f, 0.0f, 0.0f), 0.7f, 4.0f)
        .addTurbulenceAffector(0.6f, 2.2f)
        .addScaleAffector(-0.12f)
        .addAlphaAffector(0.38f)
        .addTorqueAffector(0.8f);
    auto particles = builder.build();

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

    loom::VertexLayout layout{
        .stride = static_cast<uint32_t>(sizeof(ParticleVertex)),
        .attributes = {
            {0, loom::VertexFormat::FLOAT3,
             static_cast<uint32_t>(offsetof(ParticleVertex, position))},
            {1, loom::VertexFormat::FLOAT2,
             static_cast<uint32_t>(offsetof(ParticleVertex, uv))},
            {2, loom::VertexFormat::FLOAT4,
             static_cast<uint32_t>(offsetof(ParticleVertex, color))},
        },
    };

    std::vector<ParticleVertex> vertices;
    vertices.reserve(kMaxParticles * 6);

    renderer.graph().clear();
    renderer.graph().addPass("particles", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (vertices.empty()) {
                    return;
                }
                command_buffer.bindVertexBuffer(0, buffer.view());
                command_buffer.bindMaterial(material.view(), layout);
                command_buffer.draw(static_cast<uint32_t>(vertices.size()));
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

            particles.update(delta);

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

            vertices.clear();
            for (const auto& particle : particles.particles()) {
                appendBillboard(vertices, particle, right, up);
            }

            if (!vertices.empty()) {
                const std::span<const ParticleVertex> data(vertices);
                if (auto updated = renderer.updateBuffer(
                        buffer.view(), std::as_bytes(data));
                    !updated) {
                    std::fprintf(stderr, "updateBuffer failed: %s\n",
                                 updated.error().message.c_str());
                    return false;
                }
            }

            const glm::mat4 view_projection_matrix =
                camera.viewProjection();
            const std::span<const glm::mat4> view_projection(
                &view_projection_matrix, 1);
            if (auto written = material.get()->setUniform(
                    1, std::as_bytes(view_projection));
                !written) {
                std::fprintf(stderr, "setUniform failed: %s\n",
                             written.error().message.c_str());
                return false;
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
