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

constexpr uint32_t kFaceCount = 6;

struct FaceCamera {
    glm::vec3 forward;
    glm::vec3 up;
};

struct CubeItem {
    glm::vec3          position;
    float              scale;
    loom::MaterialOwner material;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-010.png";
    CLI::App app{"Loom dynamic_cubemap sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Cube/ground texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Dynamic Cubemap",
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
    auto albedo_texture = renderer.createTexture(
        texture_result->desc, texture_result->pixels);
    if (!albedo_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     albedo_texture.error().message.c_str());
        return 1;
    }

    loom::SamplerDesc albedo_sampler;
    albedo_sampler.min_filter = loom::FilterMode::Linear;
    albedo_sampler.mag_filter = loom::FilterMode::Linear;
    albedo_sampler.address_u = loom::AddressMode::Repeat;
    albedo_sampler.address_v = loom::AddressMode::Repeat;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.5f, 10.0f), glm::vec3(0.0f, 1.4f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    const auto create_scene_material = [&](glm::vec4 color,
                                           loom::CullMode cull) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_CUBEMAP_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_CUBEMAP_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, albedo_sampler}},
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
        (void)material->get()->setTexture(0, albedo_texture->view());
        return std::move(*material);
    };

    loom::MaterialOwner ground_material = create_scene_material(
        glm::vec4(0.10f, 0.11f, 0.13f, 1.0f), loom::CullMode::Back);
    if (!ground_material) {
        return 1;
    }

    loom::builtin::meshes::PrimitiveOptions sphere_options;
    sphere_options.type = loom::builtin::meshes::PrimitiveType::Sphere;
    sphere_options.radius = 1.3f;
    sphere_options.segments = 48;
    sphere_options.rings = 24;
    sphere_options.with_texcoords = false;
    auto sphere_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(sphere_options));
    loom::builtin::meshes::PrimitiveOptions cube_options;
    cube_options.type = loom::builtin::meshes::PrimitiveType::Cube;
    cube_options.with_texcoords = true;
    auto cube_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(cube_options));
    loom::builtin::meshes::PrimitiveOptions ground_options;
    ground_options.type = loom::builtin::meshes::PrimitiveType::Plane;
    ground_options.width = 24.0f;
    ground_options.depth = 24.0f;
    ground_options.with_texcoords = true;
    auto ground_mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(ground_options));
    if (!sphere_mesh_result || !cube_mesh_result || !ground_mesh_result) {
        std::fprintf(stderr, "createMesh failed\n");
        return 1;
    }
    auto sphere_mesh = std::move(*sphere_mesh_result);
    auto cube_mesh = std::move(*cube_mesh_result);
    auto ground_mesh = std::move(*ground_mesh_result);

    const std::array<glm::vec4, 6> cube_colors = {
        glm::vec4(0.95f, 0.35f, 0.18f, 1.0f),
        glm::vec4(0.20f, 0.62f, 0.95f, 1.0f),
        glm::vec4(0.30f, 0.85f, 0.40f, 1.0f),
        glm::vec4(0.95f, 0.28f, 0.72f, 1.0f),
        glm::vec4(0.95f, 0.78f, 0.22f, 1.0f),
        glm::vec4(0.55f, 0.36f, 0.95f, 1.0f),
    };
    std::vector<CubeItem> cubes;
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        const float angle = 2.0f * 3.14159265359f *
                            static_cast<float>(i) /
                            static_cast<float>(kFaceCount);
        cubes.push_back(CubeItem{
            glm::vec3(std::cos(angle) * 4.0f,
                      0.4f + 0.7f * static_cast<float>(i % 3),
                      std::sin(angle) * 4.0f),
            1.0f + 0.12f * static_cast<float>(i),
            create_scene_material(cube_colors[i], loom::CullMode::Back)});
        if (!cubes.back().material) {
            return 1;
        }
    }

    loom::SamplerDesc reflection_sampler;
    reflection_sampler.min_filter = loom::FilterMode::Linear;
    reflection_sampler.mag_filter = loom::FilterMode::Linear;
    reflection_sampler.address_u = loom::AddressMode::ClampToEdge;
    reflection_sampler.address_v = loom::AddressMode::ClampToEdge;

    auto sphere_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_CUBEMAP_SHADER_DIR) + "/reflect.vert.spv",
        .fragment_shader =
            std::string(LOOM_CUBEMAP_SHADER_DIR) + "/reflect.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{0, 1, reflection_sampler},
                        {7, 1, reflection_sampler},
                        {8, 1, reflection_sampler},
                        {9, 1, reflection_sampler},
                        {10, 1, reflection_sampler},
                        {11, 1, reflection_sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!sphere_material_result) {
        std::fprintf(stderr, "createMaterial (reflect) failed: %s\n",
                     sphere_material_result.error().message.c_str());
        return 1;
    }
    auto sphere_material = std::move(*sphere_material_result);

    const std::array<FaceCamera, kFaceCount> face_cameras = {{
        {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
        {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}},
    }};

    std::array<loom::MaterialOwner, kFaceCount> reflection_materials;
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        reflection_materials[i] = create_scene_material(
            glm::vec4(0.85f, 0.90f, 1.0f, 1.0f), loom::CullMode::None);
        if (!reflection_materials[i]) {
            return 1;
        }
        loom::Camera face_camera;
        face_camera.setPerspective(90.0f, 1.0f, 0.1f, 50.0f);
        face_camera.lookAt(glm::vec3(0.0f),
                           face_cameras[i].forward,
                           face_cameras[i].up);
        const glm::mat4 face_vp = face_camera.viewProjection();
        const std::span<const glm::mat4> face_vp_span(&face_vp, 1);
        (void)reflection_materials[i].get()->setUniform(
            2, std::as_bytes(face_vp_span));
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Dynamic Cubemap",
            "Test: six live probe faces drive the reflective sphere",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    std::array<loom::TextureHandle, kFaceCount> face_textures{};
    renderer.graph().clear();
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        const std::string name = "face" + std::to_string(i);
        renderer.graph().addPass(
            name, [&, i, name](loom::PassBuilder& builder) {
                face_textures[i] = builder.createTexture(
                    name,
                    loom::TextureDesc{
                        .format = loom::TextureFormat::RGBA8_SRGB,
                        .width = 256,
                        .height = 256});
                const loom::TextureHandle depth = builder.createDepth(
                    name + "_depth", loom::DepthDesc{});
                builder.write(loom::ResourceHandle{face_textures[i]});
                builder.write(loom::ResourceHandle{depth});
                builder.submitItems(reflection_materials[i].view());
            });
    }
    renderer.graph().addPass("main", [&](loom::PassBuilder& builder) {
        for (const loom::TextureHandle face : face_textures) {
            builder.read(loom::ResourceHandle{face});
        }
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw = [&](const loom::Mesh& mesh,
                                      loom::MaterialHandle material) {
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(material,
                                                mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };

                draw(*ground_mesh.get(), ground_material.view());
                for (const CubeItem& cube : cubes) {
                    draw(*cube_mesh.get(), cube.material.view());
                }
                draw(*sphere_mesh.get(), sphere_material.view());
                hud.draw(command_buffer);
            });
    });

    const std::array<uint32_t, kFaceCount> face_bindings = {0, 7, 8, 9, 10, 11};
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        if (!sphere_material.get()->setTexture(face_bindings[i],
                                               face_textures[i])) {
            std::fprintf(stderr, "setTexture (face) failed\n");
            return 1;
        }
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.24f * std::sin(time * 0.14f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 10.0f, 4.5f,
                          std::cos(orbit) * 10.0f),
                glm::vec3(0.0f, 1.4f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            const glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -2.0f, 0.0f));
            const std::span<const glm::mat4> ground_world_span(
                &ground_world, 1);
            (void)ground_material.get()->setUniform(
                1, std::as_bytes(ground_world_span));
            (void)ground_material.get()->setUniform(
                2, std::as_bytes(vp_span));

            for (size_t i = 0; i < cubes.size(); ++i) {
                CubeItem& cube = cubes[i];
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), cube.position);
                world = glm::rotate(
                    world,
                    time * (0.35f + 0.05f * static_cast<float>(i)),
                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, glm::vec3(cube.scale));
                const std::span<const glm::mat4> world_span(&world, 1);
                (void)cube.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)cube.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
                renderer.draw(cube_mesh, cube.material, world);
            }

            const glm::mat4 sphere_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, 1.4f, 0.0f));
            const std::span<const glm::mat4> sphere_world_span(
                &sphere_world, 1);
            (void)sphere_material.get()->setUniform(
                1, std::as_bytes(sphere_world_span));
            (void)sphere_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            (void)sphere_material.get()->setUniform(
                3, std::as_bytes(camera_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
