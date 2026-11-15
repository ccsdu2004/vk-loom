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

struct SceneObject {
    bool                sphere = false;
    loom::MaterialOwner material;
    glm::vec3           position;
    glm::vec3           scale{1.0f};
    float               spin = 0.0f;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-012.png";
    CLI::App app{"Loom ssao sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Albedo texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: SSAO",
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

    const auto create_scene_material = [&](glm::vec4 tint) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_SSAO_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_SSAO_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)material->get()->setTexture(0, texture->view());
        const std::span<const glm::vec4> tint_span(&tint, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint_span));
        return std::move(*material);
    };

    loom::MaterialOwner ground_material =
        create_scene_material(glm::vec4(0.42f, 0.48f, 0.42f, 1.0f));
    if (!ground_material) {
        return 1;
    }

    loom::builtin::meshes::PrimitiveOptions ground_options;
    ground_options.type = loom::builtin::meshes::PrimitiveType::Plane;
    ground_options.width = 24.0f;
    ground_options.depth = 24.0f;
    ground_options.segments_x = 4;
    ground_options.segments_z = 4;
    auto ground_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(ground_options));
    if (!ground_mesh_result) {
        std::fprintf(stderr, "createMesh (ground) failed: %s\n",
                     ground_mesh_result.error().message.c_str());
        return 1;
    }
    auto ground_mesh = std::move(*ground_mesh_result);

    loom::builtin::meshes::PrimitiveOptions cube_options;
    cube_options.type = loom::builtin::meshes::PrimitiveType::Cube;
    auto cube_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(cube_options));
    loom::builtin::meshes::PrimitiveOptions sphere_options;
    sphere_options.type = loom::builtin::meshes::PrimitiveType::Sphere;
    sphere_options.radius = 0.6f;
    sphere_options.segments = 32;
    sphere_options.rings = 16;
    auto sphere_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(sphere_options));
    if (!cube_mesh_result || !sphere_mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto cube_mesh = std::move(*cube_mesh_result);
    auto sphere_mesh = std::move(*sphere_mesh_result);

    std::vector<SceneObject> objects;
    const std::array<glm::vec3, 6> positions = {
        glm::vec3(-3.0f, 0.7f, -1.0f),
        glm::vec3(0.0f, 0.9f, -2.8f),
        glm::vec3(3.0f, 0.6f, 0.5f),
        glm::vec3(-1.5f, 0.6f, 2.5f),
        glm::vec3(2.0f, 0.8f, 2.8f),
        glm::vec3(4.2f, 0.7f, -2.6f),
    };
    const std::array<glm::vec4, 6> colors = {
        glm::vec4(0.95f, 0.55f, 0.25f, 1.0f),
        glm::vec4(0.30f, 0.62f, 0.95f, 1.0f),
        glm::vec4(0.45f, 0.85f, 0.40f, 1.0f),
        glm::vec4(0.95f, 0.35f, 0.75f, 1.0f),
        glm::vec4(0.95f, 0.85f, 0.30f, 1.0f),
        glm::vec4(0.60f, 0.45f, 0.95f, 1.0f),
    };
    for (size_t i = 0; i < positions.size(); ++i) {
        const bool sphere = i % 2 == 1;
        SceneObject object;
        object.sphere = sphere;
        object.material = create_scene_material(colors[i]);
        object.position = positions[i];
        object.scale = sphere ? glm::vec3(1.1f) : glm::vec3(1.3f);
        object.spin = 0.25f + 0.08f * static_cast<float>(i);
        if (!object.material) {
            return 1;
        }
        objects.push_back(std::move(object));
    }

    loom::SamplerDesc depth_sampler;
    depth_sampler.min_filter = loom::FilterMode::Nearest;
    depth_sampler.mag_filter = loom::FilterMode::Nearest;
    depth_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    depth_sampler.address_u = loom::AddressMode::ClampToEdge;
    depth_sampler.address_v = loom::AddressMode::ClampToEdge;

    loom::SamplerDesc color_sampler;
    color_sampler.min_filter = loom::FilterMode::Linear;
    color_sampler.mag_filter = loom::FilterMode::Linear;
    color_sampler.address_u = loom::AddressMode::ClampToEdge;
    color_sampler.address_v = loom::AddressMode::ClampToEdge;

    auto ssao_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_SSAO_SHADER_DIR) + "/fullscreen.vert.spv",
        .fragment_shader =
            std::string(LOOM_SSAO_SHADER_DIR) + "/ssao.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{0, 1, depth_sampler}},
        .cull_mode = loom::CullMode::None,
    });
    if (!ssao_material_result) {
        std::fprintf(stderr, "createMaterial (ssao) failed: %s\n",
                     ssao_material_result.error().message.c_str());
        return 1;
    }
    auto ssao_material = std::move(*ssao_material_result);

    auto composite_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_SSAO_SHADER_DIR) + "/fullscreen.vert.spv",
        .fragment_shader =
            std::string(LOOM_SSAO_SHADER_DIR) + "/composite.frag.spv",
        .image_views = {{0, 1, color_sampler},
                        {7, 1, color_sampler}},
        .cull_mode = loom::CullMode::None,
    });
    if (!composite_result) {
        std::fprintf(stderr, "createMaterial (composite) failed: %s\n",
                     composite_result.error().message.c_str());
        return 1;
    }
    auto composite_material = std::move(*composite_result);

    const glm::vec3 fullscreen_positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    const glm::vec2 fullscreen_uvs[4] = {
        {0.0f, 1.0f},
        {1.0f, 1.0f},
        {1.0f, 0.0f},
        {0.0f, 0.0f},
    };
    loom::MeshData fullscreen_data = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(fullscreen_positions, 4),
        std::span<const glm::vec2>(fullscreen_uvs, 4));
    fullscreen_data.indices = {0, 1, 2, 0, 2, 3};
    auto fullscreen_result = renderer.createMesh(
        std::move(fullscreen_data));
    if (!fullscreen_result) {
        std::fprintf(stderr, "createMesh (fullscreen) failed\n");
        return 1;
    }
    auto fullscreen_mesh = std::move(*fullscreen_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "SSAO",
            "Test: depth-reconstructed ambient occlusion darkens crevices",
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

    loom::TextureHandle scene_color;
    loom::TextureHandle scene_depth;
    loom::TextureHandle ao_texture;
    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        scene_color = builder.createTexture(
            "scene_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB});
        scene_depth = builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{scene_depth});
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
                draw_fullscreen(command_buffer, ssao_material.view());
            });
    });
    renderer.graph().addPass("composite", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{scene_color});
        builder.read(loom::ResourceHandle{ao_texture});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_fullscreen(command_buffer, composite_material.view());
                hud.draw(command_buffer);
            });
    });

    (void)ssao_material.get()->setTexture(0, scene_depth);
    (void)composite_material.get()->setTexture(0, scene_color);
    (void)composite_material.get()->setTexture(7, ao_texture);

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.0f, 9.0f), glm::vec3(0.0f, 0.8f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.18f * std::sin(time * 0.18f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 9.0f, 4.0f,
                          std::cos(orbit) * 9.0f),
                glm::vec3(0.0f, 0.8f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::mat4 inverse_projection =
                glm::inverse(camera.projection());
            const std::span<const glm::mat4> inverse_span(
                &inverse_projection, 1);
            const std::span<const glm::mat4> projection_span(
                &camera.projection(), 1);
            const glm::vec4 params(0.9f, 0.035f, 1.0f, 0.0f);
            const std::span<const glm::vec4> params_span(&params, 1);
            (void)ssao_material.get()->setUniform(
                1, std::as_bytes(inverse_span));
            (void)ssao_material.get()->setUniform(
                2, std::as_bytes(projection_span));
            (void)ssao_material.get()->setUniform(
                3, std::as_bytes(params_span));

            (void)ground_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            for (const SceneObject& object : objects) {
                (void)object.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
            }

            glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f));
            renderer.draw(ground_mesh, ground_material, ground_world);
            for (const SceneObject& object : objects) {
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), object.position);
                world = glm::rotate(world, time * object.spin,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, object.scale);
                renderer.draw(object.sphere ? sphere_mesh : cube_mesh,
                              object.material, world);
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
