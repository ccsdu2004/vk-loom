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
    loom::MeshOwner     mesh;
    loom::MaterialOwner material;
    glm::vec3           position;
    glm::vec3           scale;
    float               spin = 0.0f;
    bool                sphere = false;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-007.png";
    CLI::App app{"Loom planar_reflection sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Ground texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Planar Reflection",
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
    auto ground_texture = renderer.createTexture(
        texture_result->desc, texture_result->pixels);
    if (!ground_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     ground_texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc ground_sampler;
    ground_sampler.min_filter = loom::FilterMode::Linear;
    ground_sampler.mag_filter = loom::FilterMode::Linear;
    ground_sampler.address_u = loom::AddressMode::Repeat;
    ground_sampler.address_v = loom::AddressMode::Repeat;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.2f, 10.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::builtin::meshes::PrimitiveOptions ground_options;
    ground_options.type = loom::builtin::meshes::PrimitiveType::Plane;
    ground_options.width = 24.0f;
    ground_options.depth = 24.0f;
    ground_options.with_normals = false;
    ground_options.with_texcoords = true;
    auto ground_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(ground_options));
    if (!ground_mesh_result) {
        std::fprintf(stderr, "createMesh (ground) failed: %s\n",
                     ground_mesh_result.error().message.c_str());
        return 1;
    }
    auto ground_mesh = std::move(*ground_mesh_result);

    const auto create_scene_material = [&](glm::vec4 color,
                                           loom::CullMode cull) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_REFLECTION_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_REFLECTION_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = cull,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint));
        return std::move(*material);
    };

    loom::MaterialOwner reflection_material = create_scene_material(
        glm::vec4(0.70f, 0.82f, 0.95f, 1.0f), loom::CullMode::None);
    if (!reflection_material) {
        return 1;
    }

    loom::builtin::meshes::PrimitiveOptions cube_options;
    cube_options.type = loom::builtin::meshes::PrimitiveType::Cube;
    cube_options.with_texcoords = false;
    auto cube_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(cube_options));
    loom::builtin::meshes::PrimitiveOptions sphere_options;
    sphere_options.type = loom::builtin::meshes::PrimitiveType::Sphere;
    sphere_options.radius = 0.5f;
    sphere_options.segments = 32;
    sphere_options.rings = 16;
    sphere_options.with_texcoords = false;
    auto sphere_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(sphere_options));
    if (!cube_mesh_result || !sphere_mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto cube_mesh = std::move(*cube_mesh_result);
    auto sphere_mesh = std::move(*sphere_mesh_result);

    std::vector<SceneObject> objects;
    const std::array<glm::vec3, 5> positions = {
        glm::vec3(-3.2f, 0.7f, 0.0f),
        glm::vec3(0.0f, 1.0f, -1.2f),
        glm::vec3(3.0f, 0.55f, 0.4f),
        glm::vec3(-1.2f, 0.55f, 2.4f),
        glm::vec3(2.0f, 0.9f, 2.0f),
    };
    const std::array<glm::vec4, 5> colors = {
        glm::vec4(0.92f, 0.45f, 0.20f, 1.0f),
        glm::vec4(0.25f, 0.62f, 0.95f, 1.0f),
        glm::vec4(0.35f, 0.85f, 0.42f, 1.0f),
        glm::vec4(1.0f, 0.32f, 0.72f, 1.0f),
        glm::vec4(0.88f, 0.82f, 0.30f, 1.0f),
    };
    for (size_t i = 0; i < positions.size(); ++i) {
        const bool sphere = i % 2 == 0;
        SceneObject object;
        object.sphere = sphere;
        object.position = positions[i];
        object.scale = glm::vec3(sphere ? 1.0f : 1.1f);
        object.spin = 0.25f + 0.1f * static_cast<float>(i);
        object.material = create_scene_material(colors[i],
                                                loom::CullMode::Back);
        if (!object.material) {
            return 1;
        }
        objects.push_back(std::move(object));
    }

    loom::SamplerDesc reflection_sampler;
    reflection_sampler.address_u = loom::AddressMode::ClampToEdge;
    reflection_sampler.address_v = loom::AddressMode::ClampToEdge;

    auto ground_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_REFLECTION_SHADER_DIR) + "/ground.vert.spv",
        .fragment_shader =
            std::string(LOOM_REFLECTION_SHADER_DIR) + "/ground.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0, 1, reflection_sampler},
                        {7, 1, ground_sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!ground_material_result) {
        std::fprintf(stderr, "createMaterial (ground) failed: %s\n",
                     ground_material_result.error().message.c_str());
        return 1;
    }
    auto ground_material = std::move(*ground_material_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Planar Reflection",
            "Test: mirrored scene renders into the ground reflection",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    loom::TextureHandle reflection_texture;
    renderer.graph().clear();
    renderer.graph().addPass("reflection", [&](loom::PassBuilder& builder) {
        reflection_texture = builder.createTexture(
            "reflection",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = 1024,
                              .height = 1024});
        const loom::TextureHandle depth = builder.createDepth(
            "reflection_depth",
            loom::DepthDesc{.format = loom::DepthFormat::D32,
                            .width = 1024,
                            .height = 1024});
        builder.write(loom::ResourceHandle{reflection_texture});
        builder.write(loom::ResourceHandle{depth});
        builder.submitItems(reflection_material.view());
    });
    renderer.graph().addPass("main", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.read(loom::ResourceHandle{reflection_texture});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindVertexBuffer(
                    0, ground_mesh.get()->vertexBuffer());
                command_buffer.bindIndexBuffer(
                    ground_mesh.get()->indexBuffer());
                command_buffer.bindMaterial(
                    ground_material.view(),
                    ground_mesh.get()->vertexLayout());
                command_buffer.drawIndexed(static_cast<uint32_t>(
                    ground_mesh.get()->indexCount()));

                const auto draw_object = [&](const SceneObject& object) {
                    const loom::Mesh& mesh = *(
                        object.sphere ? sphere_mesh.get() : cube_mesh.get());
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(
                        object.material.view(), mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };
                for (const SceneObject& object : objects) {
                    draw_object(object);
                }
                hud.draw(command_buffer);
            });
    });

    if (!ground_material.get()->setTexture(0, reflection_texture) ||
        !ground_material.get()->setTexture(7, ground_texture->view())) {
        std::fprintf(stderr, "setTexture (ground) failed\n");
        return 1;
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.24f * std::sin(time * 0.18f);
            const glm::vec3 eye(std::sin(orbit) * 10.0f, 4.2f,
                                std::cos(orbit) * 10.0f);
            const glm::vec3 target(0.0f, 1.0f, 0.0f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.0f));
            const std::span<const glm::mat4> ground_world_span(
                &ground_world, 1);
            (void)ground_material.get()->setUniform(
                1, std::as_bytes(ground_world_span));
            (void)ground_material.get()->setUniform(
                2, std::as_bytes(vp_span));

            const glm::vec3 mirrored_eye(eye.x, -eye.y, eye.z);
            const glm::vec3 mirrored_target(target.x, -target.y, target.z);
            loom::Camera reflection_camera;
            reflection_camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            reflection_camera.lookAt(mirrored_eye, mirrored_target,
                                     glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 reflection_vp =
                reflection_camera.viewProjection();
            const std::span<const glm::mat4> reflection_vp_span(
                &reflection_vp, 1);
            (void)reflection_material.get()->setUniform(
                2, std::as_bytes(reflection_vp_span));

            for (SceneObject& object : objects) {
                glm::mat4 world =
                    glm::translate(glm::mat4(1.0f), object.position);
                world = glm::rotate(
                    world, time * object.spin,
                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, object.scale);
                const std::span<const glm::mat4> world_span(&world, 1);
                (void)object.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)object.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
                renderer.draw(object.sphere ? sphere_mesh : cube_mesh,
                              object.material, world);
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
