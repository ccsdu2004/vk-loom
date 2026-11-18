#include <loom/Loom.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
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

    const glm::vec3 quad_positions[4] = {
        {-0.5f, 0.0f, -0.5f},
        {0.5f, 0.0f, -0.5f},
        {0.5f, 0.0f, 0.5f},
        {-0.5f, 0.0f, 0.5f},
    };
    const glm::vec2 quad_uvs[4] = {
        {0.0f, 1.0f},
        {1.0f, 1.0f},
        {1.0f, 0.0f},
        {0.0f, 0.0f},
    };
    loom::MeshData quad = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(quad_positions, 4),
        std::span<const glm::vec2>(quad_uvs, 4));
    quad.indices = {0, 2, 1, 0, 3, 2};
    auto mesh_result = renderer.createMesh(std::move(quad));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto compute_material_result = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader =
            std::string(LOOM_PARTICLE_SHADER_DIR) + "/update.comp.spv",
        .uniform_buffers = {
            {2, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .storage_buffers = {{0}, {1}},
    });
    if (!compute_material_result) {
        std::fprintf(stderr, "createMaterial (compute) failed: %s\n",
                     compute_material_result.error().message.c_str());
        return 1;
    }
    auto compute_material = std::move(*compute_material_result);

    auto particle_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_PARTICLE_SHADER_DIR) + "/particle.vert.spv",
        .fragment_shader =
            std::string(LOOM_PARTICLE_SHADER_DIR) + "/particle.frag.spv",
        .uniform_buffers = {
            {2, static_cast<uint32_t>(sizeof(glm::mat4) +
                                      2 * sizeof(glm::vec4))}},
        .storage_buffers = {{0}},
        .requires_depth = true,
        .depth_write = false,
        .blend_mode = loom::BlendMode::Additive,
        .cull_mode = loom::CullMode::None,
    });
    if (!particle_material_result) {
        std::fprintf(stderr, "createMaterial (particle) failed: %s\n",
                     particle_material_result.error().message.c_str());
        return 1;
    }
    auto particle_material = std::move(*particle_material_result);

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
                if (auto* compute = command_buffer.computeCommands()) {
                    compute->bindComputeMaterial(compute_material.view());
                    compute->dispatch((kParticleCount + 63) / 64, 1, 1);
                }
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
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                command_buffer.bindMaterial(particle_material.view(),
                                            draw_mesh.vertexLayout());
                if (auto* indirect =
                        command_buffer.indirectDrawCommands()) {
                    indirect->drawIndexedIndirect(indirect_buffer, 0, 1, 20);
                }
                hud.draw(command_buffer);
            });
    });

    (void)compute_material.get()->setStorage(0, particle_buffer);
    (void)compute_material.get()->setStorage(1, indirect_buffer);
    (void)particle_material.get()->setStorage(0, particle_buffer);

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

            const glm::vec4 params(
                time, static_cast<float>(kParticleCount), 0.0f, 0.0f);
            const std::span<const glm::vec4> params_span(&params, 1);
            (void)compute_material.get()->setUniform(
                2, std::as_bytes(params_span));

            const glm::mat4 view = camera.view();
            const glm::vec4 right(view[0][0], view[0][1], view[0][2], 0.0f);
            const glm::vec4 up(view[1][0], view[1][1], view[1][2], 0.0f);
            struct CameraBasis {
                glm::mat4 view_projection;
                glm::vec4 right;
                glm::vec4 up;
            } basis{
                camera.viewProjection(),
                right,
                up,
            };
            const std::span<const CameraBasis> basis_span(&basis, 1);
            (void)particle_material.get()->setUniform(
                2, std::as_bytes(basis_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
