#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom render diagnostics sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Render Diagnostics",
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

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_DIAGNOSTICS_SHADER_DIR) + "/debug.vert.spv",
        .fragment_shader =
            std::string(LOOM_DIAGNOSTICS_SHADER_DIR) + "/debug.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    const glm::vec4 tint(0.35f, 0.72f, 0.95f, 1.0f);
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material.get()->setUniform(3, std::as_bytes(tint_span));

    loom::QueryPoolOwner query_pool;
    if (renderer.capabilities().pipeline_statistics_query) {
        auto pool = renderer.createQueryPool(loom::QueryPoolDesc{
            .type = loom::QueryType::PipelineStatistics,
            .count = 1,
        });
        if (pool) {
            query_pool = std::move(*pool);
        }
    }

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(3.2f, 2.4f, 4.8f), glm::vec3(0.0f), 
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    renderer.graph().clear();
    renderer.graph().addPass("diagnostics", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.debugMarkerBegin("diagnostics: cube",
                                               glm::vec4(0.3f, 0.8f, 1.0f, 1.0f));
                command_buffer.bindVertexBuffer(0, mesh.get()->vertexBuffer());
                command_buffer.bindIndexBuffer(mesh.get()->indexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            mesh.get()->vertexLayout());
                auto* queries = command_buffer.queryCommands();
                if (queries != nullptr && query_pool) {
                    queries->beginQuery(query_pool.view(), 0);
                }
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(mesh.get()->indexCount()));
                if (queries != nullptr && query_pool) {
                    queries->endQuery(query_pool.view());
                }
                command_buffer.debugMarkerEnd();
            });
    });

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Render Diagnostics",
            "Test: debug markers + pipeline statistics + pass timings",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    const int result = loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (auto* queries = context.commandBuffer().queryCommands();
                queries != nullptr && query_pool) {
                queries->resetQueryPool(query_pool.view());
            }

            const float time = context.frameParams().time_seconds;
            const float orbit = 0.2f * std::sin(time * 0.18f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 5.6f, 2.4f,
                          std::cos(orbit) * 5.6f),
                glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 model =
                glm::rotate(glm::mat4(1.0f), time * 0.45f,
                            glm::vec3(0.35f, 1.0f, 0.0f));
            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> model_span(&model, 1);
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            (void)material.get()->setUniform(1, std::as_bytes(model_span));
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });

    if (query_pool) {
        auto values = renderer.readQueryPool(query_pool.view());
        if (values && values->size() >= 4) {
            std::printf(
                "pipeline statistics: input vertices=%llu primitives=%llu "
                "vertex invocations=%llu fragment invocations=%llu\n",
                static_cast<unsigned long long>((*values)[0]),
                static_cast<unsigned long long>((*values)[1]),
                static_cast<unsigned long long>((*values)[2]),
                static_cast<unsigned long long>((*values)[3]));
        }
    } else {
        std::printf("pipeline statistics queries are not supported\n");
    }
    return result;
}
