#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/effex/PostProcess.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct DrawObject {
    loom::MeshOwner     mesh;
    loom::MaterialOwner material;
    glm::mat4           base_model{1.0f};
    float               spin = 0.0f;
};

loom::MaterialOwner createGbufferMaterial(loom::Renderer& renderer,
                                          const glm::vec4& tint) {
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_DEFERRED_SHADER_DIR) + "/gbuffer.vert.spv",
        .fragment_shader =
            std::string(LOOM_DEFERRED_SHADER_DIR) + "/gbuffer.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        return {};
    }
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material->get()->setUniform(3, std::as_bytes(tint_span));
    return std::move(*material);
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom deferred lighting sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Deferred Lighting",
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

    auto sphere_a = renderer.createMesh(std::move(
        *loom::geometry::makeSphere(loom::geometry::SphereOptions{
            .radius = 1.0f, .segments = 48, .rings = 24})));
    auto sphere_b = renderer.createMesh(std::move(
        *loom::geometry::makeSphere(loom::geometry::SphereOptions{
            .radius = 1.0f, .segments = 48, .rings = 24})));
    auto sphere_c = renderer.createMesh(std::move(
        *loom::geometry::makeSphere(loom::geometry::SphereOptions{
            .radius = 1.0f, .segments = 48, .rings = 24})));
    auto cube_mesh = renderer.createMesh(std::move(
        *loom::geometry::makeCube(loom::geometry::CubeOptions{})));
    auto plane_mesh = renderer.createMesh(std::move(
        *loom::geometry::makePlane(loom::geometry::PlaneOptions{
            .width = 14.0f, .depth = 14.0f})));
    if (!sphere_a || !sphere_b || !sphere_c || !cube_mesh || !plane_mesh) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }

    const glm::vec4 ground_tint(0.22f, 0.24f, 0.28f, 1.0f);
    const glm::vec4 warm_tint(0.95f, 0.48f, 0.22f, 1.0f);
    const glm::vec4 cool_tint(0.25f, 0.55f, 0.95f, 1.0f);
    const glm::vec4 green_tint(0.32f, 0.78f, 0.42f, 1.0f);

    std::vector<DrawObject> objects;
    objects.push_back(DrawObject{
        std::move(*plane_mesh),
        createGbufferMaterial(renderer, ground_tint),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.01f, 0.0f)),
        0.0f,
    });
    objects.push_back(DrawObject{
        std::move(*sphere_a),
        createGbufferMaterial(renderer, warm_tint),
        glm::translate(glm::mat4(1.0f), glm::vec3(-2.1f, 0.0f, 0.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(1.0f)),
        0.35f,
    });
    objects.push_back(DrawObject{
        std::move(*sphere_b),
        createGbufferMaterial(renderer, cool_tint),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.35f, -0.4f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(1.25f)),
        -0.22f,
    });
    objects.push_back(DrawObject{
        std::move(*sphere_c),
        createGbufferMaterial(renderer, green_tint),
        glm::translate(glm::mat4(1.0f), glm::vec3(2.1f, 0.0f, 0.1f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(0.9f)),
        0.5f,
    });
    objects.push_back(DrawObject{
        std::move(*cube_mesh),
        createGbufferMaterial(renderer, glm::vec4(0.9f, 0.85f, 0.4f, 1.0f)),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.4f, 0.1f, -2.6f)) *
            glm::rotate(glm::mat4(1.0f), 0.55f,
                        glm::vec3(0.0f, 1.0f, 0.0f)),
        0.15f,
    });
    for (const DrawObject& object : objects) {
        if (!object.material) {
            std::fprintf(stderr, "createMaterial failed\n");
            return 1;
        }
    }

    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Linear;
    sampler.mag_filter = loom::FilterMode::Linear;
    sampler.address_u = loom::AddressMode::ClampToEdge;
    sampler.address_v = loom::AddressMode::ClampToEdge;

    auto quad_result = renderer.createMesh(loom::effex::fullscreenQuad());
    if (!quad_result) {
        std::fprintf(stderr, "fullscreen quad creation failed\n");
        return 1;
    }
    auto quad = std::move(*quad_result);

    auto lighting_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_DEFERRED_SHADER_DIR) + "/lighting.vert.spv",
        .fragment_shader =
            std::string(LOOM_DEFERRED_SHADER_DIR) + "/lighting.frag.spv",
        .uniform_buffers = {
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
            {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {
            {0, 1, sampler}, {1, 1, sampler}, {2, 1, sampler}},
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    if (!lighting_result) {
        std::fprintf(stderr, "lighting material creation failed: %s\n",
                     lighting_result.error().message.c_str());
        return 1;
    }
    auto lighting_material = std::move(*lighting_result);

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(5.0f, 3.2f, 7.0f), glm::vec3(0.0f, 0.0f, -0.6f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::TextureHandle albedo;
    loom::TextureHandle normal;
    loom::TextureHandle position;
    loom::TextureHandle depth;

    renderer.graph().clear();
    renderer.graph().addPass("gbuffer", [&](loom::PassBuilder& builder) {
        albedo = builder.createTexture(
            "albedo", loom::TextureDesc{
                          .format = loom::TextureFormat::RGBA8_UNORM});
        normal = builder.createTexture(
            "normal", loom::TextureDesc{
                          .format = loom::TextureFormat::RGBA16_FLOAT});
        position = builder.createTexture(
            "position", loom::TextureDesc{
                            .format = loom::TextureFormat::RGBA16_FLOAT});
        depth = builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});

        std::vector<loom::SubpassDesc> subpasses(1);
        subpasses[0].colors = {albedo, normal, position};
        subpasses[0].callback =
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                for (const DrawObject& object : objects) {
                    const loom::Mesh* mesh = object.mesh.get();
                    if (mesh == nullptr || !object.material) {
                        continue;
                    }
                    command_buffer.bindVertexBuffer(
                        0, mesh->vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh->indexBuffer());
                    command_buffer.bindMaterial(object.material.view(),
                                                mesh->vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh->indexCount()));
                }
            };
        builder.setSubpasses(std::move(subpasses));
    });
    renderer.graph().addPass("lighting", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{albedo});
        builder.read(loom::ResourceHandle{normal});
        builder.read(loom::ResourceHandle{position});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh* mesh = quad.get();
                command_buffer.bindVertexBuffer(0, mesh->vertexBuffer());
                command_buffer.bindIndexBuffer(mesh->indexBuffer());
                command_buffer.bindMaterial(lighting_material.view(),
                                            mesh->vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(mesh->indexCount()));
            });
    });

    (void)lighting_material.get()->setTexture(0, albedo);
    (void)lighting_material.get()->setTexture(1, normal);
    (void)lighting_material.get()->setTexture(2, position);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Deferred Lighting",
            "Test: MRT G-buffer + fullscreen lighting with a moving point light",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.32f * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 7.2f, 3.2f,
                          std::cos(orbit) * 7.2f),
                glm::vec3(0.0f, 0.0f, -0.6f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            for (DrawObject& object : objects) {
                glm::mat4 model = object.base_model;
                if (object.spin != 0.0f) {
                    model = glm::rotate(model, time * object.spin,
                                        glm::vec3(0.0f, 1.0f, 0.0f));
                }
                const std::span<const glm::mat4> model_span(&model, 1);
                (void)object.material.get()->setUniform(
                    1, std::as_bytes(model_span));
                (void)object.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
            }

            const glm::vec3 camera_position = camera.position();
            const glm::vec4 camera_uniform(camera_position, 0.0f);
            const std::span<const glm::vec4> camera_span(&camera_uniform, 1);
            (void)lighting_material.get()->setUniform(
                3, std::as_bytes(camera_span));

            const glm::vec3 light_position(
                std::sin(time * 0.8f) * 3.2f,
                1.4f + 0.7f * std::sin(time * 1.3f),
                std::cos(time * 0.8f) * 3.2f);
            const glm::vec4 light_uniform(light_position, 5.5f);
            const std::span<const glm::vec4> light_span(&light_uniform, 1);
            (void)lighting_material.get()->setUniform(
                4, std::as_bytes(light_span));

            const glm::vec4 light_color(1.0f, 0.62f, 0.32f, 2.6f);
            const std::span<const glm::vec4> color_span(&light_color, 1);
            (void)lighting_material.get()->setUniform(
                5, std::as_bytes(color_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
