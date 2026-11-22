#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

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

#ifndef LOOM_REFLECTION_DEMO_SHADER_DIR
#define LOOM_REFLECTION_DEMO_SHADER_DIR "shaders"
#endif

namespace {

constexpr uint32_t kFaceCount = 6;

enum class Mode {
    Planar,
    Cubemap,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Planar:
            return "planar";
        case Mode::Cubemap:
            return "cubemap";
    }
    return "planar";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "planar") {
        mode = Mode::Planar;
        return true;
    }
    if (value == "cubemap") {
        mode = Mode::Cubemap;
        return true;
    }
    return false;
}

std::string shader(const char* name) {
    return std::string(LOOM_REFLECTION_DEMO_SHADER_DIR) + "/" + name;
}

struct SceneObject {
    bool                sphere = false;
    loom::MaterialOwner material;
    loom::MaterialOwner reflection_material;
    glm::vec3           position;
    glm::vec3           scale;
    float               spin = 0.0f;
};

struct CubeItem {
    glm::vec3           position;
    float               scale = 1.0f;
    loom::MaterialOwner material;
};

struct FaceCamera {
    glm::vec3 forward;
    glm::vec3 up;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string initial_mode = "planar";
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-010.png";
    CLI::App app{"Loom reflection demo (planar + dynamic cubemap)"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", initial_mode,
                   "Initial mode: planar, cubemap");
    app.add_option("--texture", texture_path, "Ground/albedo texture path");
    CLI11_PARSE(app, argc, argv);

    Mode active_mode = Mode::Planar;
    if (!parseMode(initial_mode, active_mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using planar\n",
                     initial_mode.c_str());
        active_mode = Mode::Planar;
    }
    std::printf("mode: %s (1=planar, 2=cubemap)\n", modeName(active_mode));

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Reflection Demo",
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

    loom::SamplerDesc reflection_sampler;
    reflection_sampler.min_filter = loom::FilterMode::Linear;
    reflection_sampler.mag_filter = loom::FilterMode::Linear;
    reflection_sampler.address_u = loom::AddressMode::ClampToEdge;
    reflection_sampler.address_v = loom::AddressMode::ClampToEdge;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.2f, 10.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::geometry::PrimitiveOptions planar_ground_options;
    planar_ground_options.type = loom::geometry::PrimitiveType::Plane;
    planar_ground_options.width = 24.0f;
    planar_ground_options.depth = 24.0f;
    planar_ground_options.with_normals = false;
    planar_ground_options.with_texcoords = true;
    auto planar_ground_result = renderer.createMesh(
        loom::geometry::makePrimitive(planar_ground_options));
    if (!planar_ground_result) {
        std::fprintf(stderr, "createMesh (planar ground) failed: %s\n",
                     planar_ground_result.error().message.c_str());
        return 1;
    }
    auto planar_ground_mesh = std::move(*planar_ground_result);

    loom::geometry::PrimitiveOptions planar_cube_options;
    planar_cube_options.type = loom::geometry::PrimitiveType::Cube;
    planar_cube_options.with_texcoords = false;
    auto planar_cube_result = renderer.createMesh(
        loom::geometry::makePrimitive(planar_cube_options));
    loom::geometry::PrimitiveOptions planar_sphere_options;
    planar_sphere_options.type = loom::geometry::PrimitiveType::Sphere;
    planar_sphere_options.radius = 0.5f;
    planar_sphere_options.segments = 32;
    planar_sphere_options.rings = 16;
    planar_sphere_options.with_texcoords = false;
    auto planar_sphere_result = renderer.createMesh(
        loom::geometry::makePrimitive(planar_sphere_options));
    if (!planar_cube_result || !planar_sphere_result) {
        std::fprintf(stderr, "createMesh (planar scene) failed\n");
        return 1;
    }
    auto planar_cube_mesh = std::move(*planar_cube_result);
    auto planar_sphere_mesh = std::move(*planar_sphere_result);

    loom::geometry::PrimitiveOptions cube_ground_options;
    cube_ground_options.type = loom::geometry::PrimitiveType::Plane;
    cube_ground_options.width = 24.0f;
    cube_ground_options.depth = 24.0f;
    cube_ground_options.with_texcoords = true;
    auto cube_ground_result = renderer.createMesh(
        loom::geometry::makePrimitive(cube_ground_options));
    loom::geometry::PrimitiveOptions cube_mesh_options;
    cube_mesh_options.type = loom::geometry::PrimitiveType::Cube;
    cube_mesh_options.with_texcoords = true;
    auto cube_mesh_result = renderer.createMesh(
        loom::geometry::makePrimitive(cube_mesh_options));
    loom::geometry::PrimitiveOptions cube_sphere_options;
    cube_sphere_options.type = loom::geometry::PrimitiveType::Sphere;
    cube_sphere_options.radius = 1.3f;
    cube_sphere_options.segments = 48;
    cube_sphere_options.rings = 24;
    cube_sphere_options.with_texcoords = false;
    auto cube_sphere_result = renderer.createMesh(
        loom::geometry::makePrimitive(cube_sphere_options));
    if (!cube_ground_result || !cube_mesh_result || !cube_sphere_result) {
        std::fprintf(stderr, "createMesh (cubemap scene) failed\n");
        return 1;
    }
    auto cube_ground_mesh = std::move(*cube_ground_result);
    auto cube_mesh = std::move(*cube_mesh_result);
    auto cube_sphere_mesh = std::move(*cube_sphere_result);

    const auto make_planar_material = [&](glm::vec4 color,
                                          loom::CullMode cull) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("planar_scene.vert.spv"),
            .fragment_shader = shader("planar_scene.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = cull,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (planar scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint));
        return std::move(*material);
    };

    const auto make_cube_material = [&](glm::vec4 color,
                                        loom::CullMode cull) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("cube_scene.vert.spv"),
            .fragment_shader = shader("cube_scene.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, ground_sampler}},
            .requires_depth = true,
            .cull_mode = cull,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (cube scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint));
        (void)material->get()->setTexture(0, ground_texture->view());
        return std::move(*material);
    };

    std::vector<SceneObject> planar_objects;
    const std::array<glm::vec3, 5> planar_positions = {
        glm::vec3(-3.2f, 0.7f, 0.0f),
        glm::vec3(0.0f, 1.0f, -1.2f),
        glm::vec3(3.0f, 0.55f, 0.4f),
        glm::vec3(-1.2f, 0.55f, 2.4f),
        glm::vec3(2.0f, 0.9f, 2.0f),
    };
    const std::array<glm::vec4, 5> planar_colors = {
        glm::vec4(0.92f, 0.45f, 0.20f, 1.0f),
        glm::vec4(0.25f, 0.62f, 0.95f, 1.0f),
        glm::vec4(0.35f, 0.85f, 0.42f, 1.0f),
        glm::vec4(1.0f, 0.32f, 0.72f, 1.0f),
        glm::vec4(0.88f, 0.82f, 0.30f, 1.0f),
    };
    for (size_t i = 0; i < planar_positions.size(); ++i) {
        SceneObject object;
        object.sphere = i % 2 == 0;
        object.position = planar_positions[i];
        object.scale = glm::vec3(object.sphere ? 1.0f : 1.1f);
        object.spin = 0.25f + 0.1f * static_cast<float>(i);
        object.material =
            make_planar_material(planar_colors[i], loom::CullMode::Back);
        object.reflection_material =
            make_planar_material(planar_colors[i], loom::CullMode::None);
        if (!object.material || !object.reflection_material) {
            return 1;
        }
        planar_objects.push_back(std::move(object));
    }

    auto planar_ground_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("planar_ground.vert.spv"),
            .fragment_shader = shader("planar_ground.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .image_views = {{0, 1, reflection_sampler},
                            {7, 1, ground_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
    if (!planar_ground_material_result) {
        std::fprintf(stderr, "createMaterial (planar ground) failed: %s\n",
                     planar_ground_material_result.error().message.c_str());
        return 1;
    }
    auto planar_ground_material =
        std::move(*planar_ground_material_result);

    loom::MaterialOwner cube_ground_material = make_cube_material(
        glm::vec4(0.10f, 0.11f, 0.13f, 1.0f), loom::CullMode::Back);
    if (!cube_ground_material) {
        return 1;
    }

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
            make_cube_material(cube_colors[i], loom::CullMode::Back)});
        if (!cubes.back().material) {
            return 1;
        }
    }

    auto cube_sphere_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("cube_reflect.vert.spv"),
            .fragment_shader = shader("cube_reflect.frag.spv"),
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
    if (!cube_sphere_material_result) {
        std::fprintf(stderr, "createMaterial (cube reflect) failed: %s\n",
                     cube_sphere_material_result.error().message.c_str());
        return 1;
    }
    auto cube_sphere_material = std::move(*cube_sphere_material_result);

    const std::array<FaceCamera, kFaceCount> face_cameras = {{
        {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        {{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
        {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}},
    }};

    std::array<loom::MaterialOwner, kFaceCount> cube_reflection_materials;
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        cube_reflection_materials[i] = make_cube_material(
            glm::vec4(0.85f, 0.90f, 1.0f, 1.0f), loom::CullMode::None);
        if (!cube_reflection_materials[i]) {
            return 1;
        }
        loom::Camera face_camera;
        face_camera.setPerspective(90.0f, 1.0f, 0.1f, 50.0f);
        face_camera.lookAt(glm::vec3(0.0f), face_cameras[i].forward,
                           face_cameras[i].up);
        const glm::mat4 face_vp = face_camera.viewProjection();
        const std::span<const glm::mat4> face_vp_span(&face_vp, 1);
        (void)cube_reflection_materials[i].get()->setUniform(
            2, std::as_bytes(face_vp_span));
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Reflection Demo",
            "Keys 1/2: planar / cubemap",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    loom::TextureHandle reflection_texture;
    std::array<loom::TextureHandle, kFaceCount> face_textures{};
    renderer.graph().clear();
    renderer.graph().addPass(
        "planar_reflection", [&](loom::PassBuilder& builder) {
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
            builder.setCallback(
                [&](loom::CommandBuffer& command_buffer,
                    const loom::FrameParams&) {
                    if (active_mode != Mode::Planar) {
                        return;
                    }
                    for (const SceneObject& object : planar_objects) {
                        const loom::Mesh& mesh =
                            *(object.sphere ? planar_sphere_mesh.get()
                                            : planar_cube_mesh.get());
                        command_buffer.bindVertexBuffer(
                            0, mesh.vertexBuffer());
                        command_buffer.bindIndexBuffer(
                            mesh.indexBuffer());
                        command_buffer.bindMaterial(
                            object.reflection_material.view(),
                            mesh.vertexLayout());
                        command_buffer.drawIndexed(static_cast<uint32_t>(
                            mesh.indexCount()));
                    }
                });
        });
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        const std::string name = "cube_face_" + std::to_string(i);
        renderer.graph().addPass(
            name, [&, i, name](loom::PassBuilder& builder) {
                face_textures[i] = builder.createTexture(
                    name,
                    loom::TextureDesc{
                        .format = loom::TextureFormat::RGBA8_SRGB,
                        .width = 256,
                        .height = 256});
                const loom::TextureHandle depth = builder.createDepth(
                    name + "_depth",
                    loom::DepthDesc{.format = loom::DepthFormat::D32,
                                    .width = 256,
                                    .height = 256});
                builder.write(loom::ResourceHandle{face_textures[i]});
                builder.write(loom::ResourceHandle{depth});
                builder.submitItems(
                    cube_reflection_materials[i].view());
            });
    }
    renderer.graph().addPass("main", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{reflection_texture});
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
                if (active_mode == Mode::Planar) {
                    draw(*planar_ground_mesh.get(),
                         planar_ground_material.view());
                    for (const SceneObject& object : planar_objects) {
                        draw(*(object.sphere ? planar_sphere_mesh.get()
                                             : planar_cube_mesh.get()),
                             object.material.view());
                    }
                } else {
                    draw(*cube_ground_mesh.get(),
                         cube_ground_material.view());
                    for (const CubeItem& cube : cubes) {
                        draw(*cube_mesh.get(), cube.material.view());
                    }
                    draw(*cube_sphere_mesh.get(),
                         cube_sphere_material.view());
                }
                hud.draw(command_buffer);
            });
    });

    if (!planar_ground_material.get()->setTexture(
            0, reflection_texture) ||
        !planar_ground_material.get()->setTexture(
            7, ground_texture->view())) {
        std::fprintf(stderr, "setTexture (planar ground) failed\n");
        return 1;
    }

    const std::array<uint32_t, kFaceCount> face_bindings = {
        0, 7, 8, 9, 10, 11};
    for (uint32_t i = 0; i < kFaceCount; ++i) {
        if (!cube_sphere_material.get()->setTexture(
                face_bindings[i], face_textures[i])) {
            std::fprintf(stderr, "setTexture (cube face) failed\n");
            return 1;
        }
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::Num1).pressed) {
                active_mode = Mode::Planar;
                std::printf("mode: planar\n");
            }
            if (window.keyState(loom::Key::Num2).pressed) {
                active_mode = Mode::Cubemap;
                std::printf("mode: cubemap\n");
            }

            const float time = context.frameParams().time_seconds;
            const bool planar = active_mode == Mode::Planar;
            const float orbit =
                0.24f * std::sin(time * (planar ? 0.18f : 0.14f));
            const float eye_height = planar ? 4.2f : 4.5f;
            const glm::vec3 target(0.0f, planar ? 1.0f : 1.4f, 0.0f);
            const glm::vec3 eye(std::sin(orbit) * 10.0f, eye_height,
                                std::cos(orbit) * 10.0f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);

            const glm::mat4 planar_ground_world =
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f));
            const std::span<const glm::mat4> planar_ground_span(
                &planar_ground_world, 1);
            (void)planar_ground_material.get()->setUniform(
                1, std::as_bytes(planar_ground_span));
            (void)planar_ground_material.get()->setUniform(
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

            for (SceneObject& object : planar_objects) {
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
                (void)object.reflection_material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)object.reflection_material.get()->setUniform(
                    2, std::as_bytes(reflection_vp_span));
            }

            const glm::mat4 cube_ground_world =
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -2.0f, 0.0f));
            const std::span<const glm::mat4> cube_ground_span(
                &cube_ground_world, 1);
            (void)cube_ground_material.get()->setUniform(
                1, std::as_bytes(cube_ground_span));
            (void)cube_ground_material.get()->setUniform(
                2, std::as_bytes(vp_span));

            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            for (size_t i = 0; i < cubes.size(); ++i) {
                CubeItem& cube = cubes[i];
                glm::mat4 world =
                    glm::translate(glm::mat4(1.0f), cube.position);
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
                if (!planar) {
                    renderer.draw(cube_mesh, cube.material, world);
                }
            }

            const glm::mat4 sphere_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, 1.4f, 0.0f));
            const std::span<const glm::mat4> sphere_world_span(
                &sphere_world, 1);
            (void)cube_sphere_material.get()->setUniform(
                1, std::as_bytes(sphere_world_span));
            (void)cube_sphere_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            (void)cube_sphere_material.get()->setUniform(
                3, std::as_bytes(camera_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
