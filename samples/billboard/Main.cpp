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

struct BillboardInstance {
    glm::vec4 center_size;
    glm::vec4 color;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/smile.png";
    CLI::App app{"Loom billboard sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Sprite texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Billboard",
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

    auto texture_result = loom::importTexture(texture_path);
    if (!texture_result) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto sprite_texture = renderer.createTexture(
        texture_result->desc, texture_result->pixels);
    if (!sprite_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     sprite_texture.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 2.0f, 8.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::builtin::meshes::PrimitiveOptions quad_options;
    quad_options.type = loom::builtin::meshes::PrimitiveType::Plane;
    quad_options.width = 1.0f;
    quad_options.depth = 1.0f;
    quad_options.with_normals = false;
    quad_options.with_texcoords = true;
    auto mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(quad_options));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    loom::VertexLayout instance_layout;
    instance_layout.stride = sizeof(BillboardInstance);
    instance_layout.input_rate = loom::VertexInputRate::PerInstance;
    instance_layout.attributes = {
        {3, loom::VertexFormat::FLOAT4, 0},
        {4, loom::VertexFormat::FLOAT4, 16},
    };

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_BILLBOARD_SHADER_DIR) + "/billboard.vert.spv",
        .fragment_shader =
            std::string(LOOM_BILLBOARD_SHADER_DIR) + "/billboard.frag.spv",
        .uniform_buffers = {
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(2 * sizeof(glm::vec4))}},
        .image_views = {{0, 1, loom::SamplerDesc{}}},
        .instance_layout = instance_layout,
        .requires_depth = true,
        .depth_write = false,
        .blend_mode = loom::BlendMode::AlphaBlend,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setTexture(0, sprite_texture->view());

    std::vector<BillboardInstance> instances;
    instances.reserve(28);
    const std::vector<glm::vec4> colors = {
        glm::vec4(1.0f, 0.45f, 0.2f, 1.0f),
        glm::vec4(0.25f, 0.65f, 1.0f, 1.0f),
        glm::vec4(0.45f, 1.0f, 0.55f, 1.0f),
        glm::vec4(1.0f, 0.35f, 0.8f, 1.0f),
    };
    for (int z = -2; z <= 2; ++z) {
        for (int x = -3; x <= 3; ++x) {
            const float y = 1.0f + 0.35f * std::sin(
                                       static_cast<float>(x + z) * 0.9f);
            instances.push_back(BillboardInstance{
                glm::vec4(static_cast<float>(x) * 1.25f, y,
                          static_cast<float>(z) * 1.1f,
                          0.85f + 0.1f * static_cast<float>((x + z) & 1)),
                colors[static_cast<size_t>((x + z + 8) % 4)]});
        }
    }

    auto instance_buffer = renderer.createBuffer(
        loom::BufferDesc{.size_bytes = instances.size() *
                                       sizeof(BillboardInstance)},
        std::as_bytes(std::span<const BillboardInstance>(instances)));
    if (!instance_buffer) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     instance_buffer.error().message.c_str());
        return 1;
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Billboard",
            "Test: sprites stay camera-facing while the camera orbits",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("billboard", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                command_buffer.bindInstanceBuffer(
                    loom::kInstanceVertexBinding, instance_buffer->view());
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(draw_mesh.indexCount()),
                    static_cast<uint32_t>(instances.size()));
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.24f * std::sin(time * 0.25f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 8.0f, 2.0f,
                          std::cos(orbit) * 8.0f),
                glm::vec3(0.0f, 1.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::mat4 view = camera.view();
            const glm::vec4 right(view[0][0], view[0][1], view[0][2], 0.0f);
            const glm::vec4 up(view[1][0], view[1][1], view[1][2], 0.0f);
            const std::array<glm::vec4, 2> basis = {right, up};
            const std::span<const glm::vec4> basis_span(basis.data(), 2);

            (void)material.get()->setUniform(2, std::as_bytes(vp_span));
            (void)material.get()->setUniform(3, std::as_bytes(basis_span));
            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
