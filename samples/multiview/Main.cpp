#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/builtin/Meshes.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr size_t kViewCount = 3;

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-003.png";
    CLI::App app{"Loom multiview sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Object texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Multiview",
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
    const loom::DeviceCapabilities& caps = renderer.capabilities();
    if (!caps.multi_viewport || caps.max_viewports < kViewCount) {
        std::fprintf(stderr, "device supports only %u viewports\n",
                     caps.max_viewports);
        return 1;
    }

    auto texture_result = loom::importTexture(texture_path);
    if (!texture_result) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto texture = renderer.createTexture(texture_result->desc,
                                          texture_result->pixels);
    if (!texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Linear;
    sampler.mag_filter = loom::FilterMode::Linear;
    sampler.address_u = loom::AddressMode::Repeat;
    sampler.address_v = loom::AddressMode::Repeat;

    auto mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(
            loom::builtin::meshes::PrimitiveOptions{
                .type = loom::builtin::meshes::PrimitiveType::Cylinder,
                .radius = 1.0f,
                .height = 2.4f,
                .segments = 48}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_MULTIVIEW_SHADER_DIR) + "/object.vert.spv",
        .fragment_shader =
            std::string(LOOM_MULTIVIEW_SHADER_DIR) + "/object.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(kViewCount * sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{0, 1, sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
        .viewport_count = static_cast<uint32_t>(kViewCount),
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setTexture(0, texture->view());
    const glm::vec4 tint(0.86f, 0.90f, 0.78f, 1.0f);
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material.get()->setUniform(3, std::as_bytes(tint_span));

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Multiview",
            "Test: one draw, three viewports show the same object from "
            "different angles",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("multiview", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const uint32_t width = window.width();
                const uint32_t height = window.height();
                const uint32_t view_width = width / kViewCount;
                std::array<loom::Viewport, kViewCount> viewports{};
                std::array<loom::Rect2D, kViewCount> scissors{};
                for (size_t i = 0; i < kViewCount; ++i) {
                    const uint32_t x = static_cast<uint32_t>(i) * view_width;
                    const uint32_t w = (i + 1 == kViewCount)
                        ? width - x
                        : view_width;
                    viewports[i] = loom::Viewport{
                        static_cast<float>(x), 0.0f,
                        static_cast<float>(w),
                        static_cast<float>(height), 0.0f, 1.0f};
                    scissors[i] = loom::Rect2D{
                        static_cast<int32_t>(x), 0,
                        w, height};
                }
                command_buffer.setViewports(viewports);
                command_buffer.setScissors(scissors);

                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(draw_mesh.indexCount()),
                    static_cast<uint32_t>(kViewCount));

                command_buffer.setViewport(
                    loom::Viewport{0.0f, 0.0f,
                                   static_cast<float>(width),
                                   static_cast<float>(height), 0.0f, 1.0f});
                command_buffer.setScissor(
                    loom::Rect2D{0, 0, width, height});
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float aspect =
                (static_cast<float>(window.width()) / kViewCount) /
                static_cast<float>(window.height());

            std::array<glm::mat4, kViewCount> view_projections{};
            const std::array<glm::vec3, kViewCount> eyes = {
                glm::vec3(0.0f, 2.0f, 6.0f),
                glm::vec3(6.0f, 2.0f, 0.0f),
                glm::vec3(-4.5f, 5.0f, 4.5f),
            };
            for (size_t i = 0; i < kViewCount; ++i) {
                loom::Camera camera;
                camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
                camera.lookAt(eyes[i], glm::vec3(0.0f, 0.0f, 0.0f),
                              glm::vec3(0.0f, 1.0f, 0.0f));
                view_projections[i] = camera.viewProjection();
            }

            glm::mat4 world = glm::rotate(
                glm::mat4(1.0f), time * 0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
            world = glm::rotate(world, 0.25f, glm::vec3(1.0f, 0.0f, 0.0f));
            const std::span<const glm::mat4> world_span(&world, 1);
            const std::span<const glm::mat4> vp_span(
                view_projections.data(), view_projections.size());
            (void)material.get()->setUniform(1, std::as_bytes(world_span));
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
