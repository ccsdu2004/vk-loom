#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/Passes.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_SHADOW_DEMO_SHADER_DIR
#define LOOM_SHADOW_DEMO_SHADER_DIR "shaders"
#endif

namespace {

enum class Mode {
    Single,
    Cascaded,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Single:
            return "single";
        case Mode::Cascaded:
            return "cascaded";
    }
    return "single";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "single") {
        mode = Mode::Single;
        return true;
    }
    if (value == "cascaded") {
        mode = Mode::Cascaded;
        return true;
    }
    return false;
}

std::string shader(const char* name) {
    return std::string(LOOM_SHADOW_DEMO_SHADER_DIR) + "/" + name;
}

constexpr uint32_t kCascadeCount = 3;
constexpr float kNearPlane = 0.1f;
constexpr float kFarPlane = 80.0f;
constexpr float kSplit1 = 14.0f;
constexpr float kSplit2 = 34.0f;

glm::mat4 cascadeMatrix(const glm::mat4& inverse_view_projection,
                        const glm::vec3& light_direction, float split_near,
                        float split_far) {
    std::array<glm::vec3, 4> near_corners;
    std::array<glm::vec3, 4> far_corners;
    size_t index = 0;
    for (int x : {-1, 1}) {
        for (int y : {-1, 1}) {
            const glm::vec4 near_ndc(
                static_cast<float>(x), static_cast<float>(y), 0.0f, 1.0f);
            const glm::vec4 far_ndc(
                static_cast<float>(x), static_cast<float>(y), 1.0f, 1.0f);
            const glm::vec4 near_world = inverse_view_projection * near_ndc;
            const glm::vec4 far_world = inverse_view_projection * far_ndc;
            near_corners[index] = glm::vec3(near_world) / near_world.w;
            far_corners[index] = glm::vec3(far_world) / far_world.w;
            ++index;
        }
    }

    const float t_near = (split_near - kNearPlane) / (kFarPlane - kNearPlane);
    const float t_far = (split_far - kNearPlane) / (kFarPlane - kNearPlane);
    std::array<glm::vec3, 8> corners;
    glm::vec3 center(0.0f);
    for (size_t i = 0; i < 4; ++i) {
        corners[i] = glm::mix(near_corners[i], far_corners[i], t_near);
        corners[i + 4] = glm::mix(near_corners[i], far_corners[i], t_far);
        center += corners[i] + corners[i + 4];
    }
    center /= 8.0f;

    float radius = 0.0f;
    for (const glm::vec3& corner : corners) {
        radius = std::max(radius, glm::length(corner - center));
    }
    radius = std::max(std::ceil(radius * 16.0f) / 16.0f, 1.0f);

    const glm::vec3 light_eye =
        center - light_direction * (radius + 60.0f);
    const glm::mat4 light_view = glm::lookAt(
        light_eye, center, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 light_projection = glm::orthoZO(
        -radius, radius, -radius, radius, 0.1f, radius * 2.0f + 120.0f);
    return light_projection * light_view;
}

struct SceneItem {
    glm::vec3 position;
    float scale;
    float spin;
};

loom::SamplerDesc shadowSampler() {
    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Nearest;
    sampler.mag_filter = loom::FilterMode::Nearest;
    sampler.mipmap_mode = loom::MipmapMode::Nearest;
    sampler.address_u = loom::AddressMode::ClampToEdge;
    sampler.address_v = loom::AddressMode::ClampToEdge;
    return sampler;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string initial_mode = "single";
    CLI::App app{"Loom shadow demo sample (single + cascaded)"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", initial_mode, "Initial mode: single, cascaded");
    CLI11_PARSE(app, argc, argv);

    Mode mode = Mode::Single;
    if (!parseMode(initial_mode, mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using single\n",
                     initial_mode.c_str());
        mode = Mode::Single;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Shadow Demo",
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

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 3.4f, 9.0f), glm::vec3(0.0f, -0.2f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    const glm::vec3 single_light_direction =
        glm::normalize(glm::vec3(-0.6f, -1.0f, -0.6f));
    const glm::vec3 single_light_eye = -single_light_direction * 15.0f;
    const glm::mat4 single_light_view = glm::lookAt(
        single_light_eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 single_light_projection =
        glm::orthoZO(-9.0f, 9.0f, -9.0f, 9.0f, 0.1f, 50.0f);
    const glm::mat4 single_light_view_projection =
        single_light_projection * single_light_view;
    const std::span<const glm::mat4> single_light_span(
        &single_light_view_projection, 1);

    const glm::vec3 cascade_light_direction =
        glm::normalize(glm::vec3(-0.55f, -1.0f, -0.35f));

    const loom::SamplerDesc shadow_sampler = shadowSampler();

    auto single_shadow_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("single_shadow.vert.spv"),
            .fragment_shader = shader("single_shadow.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
    if (!single_shadow_material_result) {
        std::fprintf(stderr, "createMaterial (single shadow) failed: %s\n",
                     single_shadow_material_result.error().message.c_str());
        return 1;
    }
    auto single_shadow_material = std::move(*single_shadow_material_result);
    if (!single_shadow_material.get()->setUniform(
            2, std::as_bytes(single_light_span))) {
        std::fprintf(stderr, "setUniform (single light) failed\n");
        return 1;
    }

    std::array<loom::MaterialOwner, kCascadeCount> cascade_shadow_materials;
    for (uint32_t i = 0; i < kCascadeCount; ++i) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("cascaded_shadow.vert.spv"),
            .fragment_shader = shader("cascaded_shadow.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (cascade shadow) failed: %s\n",
                         material.error().message.c_str());
            return 1;
        }
        cascade_shadow_materials[i] = std::move(*material);
    }

    const auto create_single_scene_material = [&](glm::vec4 color) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("single_scene.vert.spv"),
            .fragment_shader = shader("single_scene.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::mat4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, shadow_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (single scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)material->get()->setUniform(
            3, std::as_bytes(single_light_span));
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(4, std::as_bytes(tint));
        return std::move(*material);
    };

    auto single_ground_material =
        create_single_scene_material(glm::vec4(0.42f, 0.45f, 0.5f, 1.0f));
    auto single_cube_material =
        create_single_scene_material(glm::vec4(0.9f, 0.52f, 0.25f, 1.0f));
    if (!single_ground_material || !single_cube_material) {
        return 1;
    }

    const auto create_cascade_scene_material = [&](glm::vec4 color) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("cascaded_scene.vert.spv"),
            .fragment_shader = shader("cascaded_scene.frag.spv"),
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(3 * sizeof(glm::mat4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))},
                {5, static_cast<uint32_t>(sizeof(glm::vec4))},
                {6, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, shadow_sampler},
                            {7, 1, shadow_sampler},
                            {8, 1, shadow_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (cascade scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(6, std::as_bytes(tint));
        return std::move(*material);
    };

    loom::MaterialOwner cascade_ground_material =
        create_cascade_scene_material(glm::vec4(0.42f, 0.45f, 0.50f, 1.0f));
    if (!cascade_ground_material) {
        return 1;
    }

    const std::array<glm::vec4, 3> palette = {
        glm::vec4(0.92f, 0.50f, 0.22f, 1.0f),
        glm::vec4(0.24f, 0.62f, 0.90f, 1.0f),
        glm::vec4(0.42f, 0.80f, 0.38f, 1.0f),
    };
    const std::array<glm::vec3, 8> cascade_positions = {
        glm::vec3(-10.0f, -0.45f, -7.0f),
        glm::vec3(-6.0f, -0.45f, 5.0f),
        glm::vec3(-1.0f, -0.20f, -2.0f),
        glm::vec3(4.0f, -0.45f, 6.0f),
        glm::vec3(9.0f, -0.45f, -5.0f),
        glm::vec3(12.0f, -0.45f, 3.0f),
        glm::vec3(0.0f, -0.45f, 10.0f),
        glm::vec3(6.0f, -0.45f, -10.0f),
    };
    const std::array<float, 8> cascade_scales = {
        1.6f, 1.3f, 2.0f, 1.5f, 1.7f, 1.2f, 1.4f, 1.1f};
    const std::array<float, 8> cascade_spins = {
        0.24f, -0.36f, 0.18f, 0.42f, -0.28f, 0.34f, -0.22f, 0.48f};

    struct CascadeItem {
        SceneItem item;
        loom::MaterialOwner material;
    };

    std::vector<CascadeItem> cascade_cubes;
    cascade_cubes.reserve(cascade_positions.size());
    for (size_t i = 0; i < cascade_positions.size(); ++i) {
        cascade_cubes.push_back(CascadeItem{
            SceneItem{cascade_positions[i], cascade_scales[i],
                      cascade_spins[i]},
            create_cascade_scene_material(palette[i % palette.size()])});
        if (!cascade_cubes.back().material) {
            return 1;
        }
    }

    const std::vector<SceneItem> single_cubes = {
        {{-2.6f, -0.45f, 0.5f}, 1.5f, 0.35f},
        {{0.0f, -0.45f, -0.6f}, 1.8f, -0.25f},
        {{2.5f, -0.45f, 0.7f}, 1.4f, 0.5f},
        {{0.9f, -0.2f, -2.4f}, 1.1f, -0.6f},
    };

    loom::TextureHandle single_shadow_map;
    std::array<loom::TextureHandle, kCascadeCount> cascade_shadow_maps{};

    renderer.graph().clear();
    const loom::samples::CallbackPassResult single_shadow_pass =
        loom::samples::addCallbackPass(
            renderer.graph(),
            loom::samples::CallbackPassDesc{
                .name = "single_shadow",
                .depth_desc = loom::DepthDesc{.format = loom::DepthFormat::D32,
                                              .width = 2048,
                                              .height = 2048},
                .create_depth = true,
                .override_material = single_shadow_material.view(),
                .submit_items = true,
            });
    single_shadow_map = single_shadow_pass.depth;

    for (uint32_t i = 0; i < kCascadeCount; ++i) {
        const std::string name = "cascade_shadow" + std::to_string(i);
        const loom::samples::CallbackPassResult cascade_pass =
            loom::samples::addCallbackPass(
                renderer.graph(),
                loom::samples::CallbackPassDesc{
                    .name = name,
                    .depth_desc = loom::DepthDesc{
                        .format = loom::DepthFormat::D32,
                        .width = 1024,
                        .height = 1024},
                    .create_depth = true,
                    .override_material = cascade_shadow_materials[i].view(),
                    .submit_items = true,
                });
        cascade_shadow_maps[i] = cascade_pass.depth;
    }

    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.read(loom::ResourceHandle{single_shadow_map});
        for (const loom::TextureHandle shadow_map : cascade_shadow_maps) {
            builder.read(loom::ResourceHandle{shadow_map});
        }
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams& frame_params) {
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());

                const float time = frame_params.time_seconds;
                const auto draw = [&](loom::MaterialHandle material,
                                      const glm::mat4& world) {
                    const std::span<const glm::mat4> world_span(&world, 1);
                    (void)material.get()->setUniform(
                        1, std::as_bytes(world_span));
                    command_buffer.bindMaterial(
                        material, draw_mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(draw_mesh.indexCount()));
                };

                if (mode == Mode::Single) {
                    const glm::mat4 view_projection =
                        camera.viewProjection();
                    const std::span<const glm::mat4> view_projection_span(
                        &view_projection, 1);
                    (void)single_ground_material.get()->setUniform(
                        2, std::as_bytes(view_projection_span));
                    (void)single_cube_material.get()->setUniform(
                        2, std::as_bytes(view_projection_span));

                    glm::mat4 ground = glm::translate(
                        glm::mat4(1.0f), glm::vec3(0.0f, -1.3f, 0.0f));
                    ground = glm::scale(ground, glm::vec3(12.0f, 0.1f, 12.0f));
                    draw(single_ground_material.view(), ground);

                    for (size_t index = 0; index < single_cubes.size();
                         ++index) {
                        const SceneItem& item = single_cubes[index];
                        glm::mat4 world = glm::translate(
                            glm::mat4(1.0f), item.position);
                        world = glm::rotate(
                            world,
                            time * item.spin +
                                static_cast<float>(index) * 0.4f,
                            glm::vec3(0.0f, 1.0f, 0.0f));
                        world = glm::scale(world, glm::vec3(item.scale));
                        draw(single_cube_material.view(), world);
                    }
                } else {
                    glm::mat4 ground = glm::translate(
                        glm::mat4(1.0f), glm::vec3(0.0f, -1.3f, 0.0f));
                    ground = glm::scale(ground, glm::vec3(38.0f, 0.1f, 38.0f));
                    draw(cascade_ground_material.view(), ground);

                    for (size_t index = 0; index < cascade_cubes.size();
                         ++index) {
                        CascadeItem& cube = cascade_cubes[index];
                        glm::mat4 world = glm::translate(
                            glm::mat4(1.0f), cube.item.position);
                        world = glm::rotate(
                            world,
                            time * cube.item.spin +
                                static_cast<float>(index) * 0.4f,
                            glm::vec3(0.0f, 1.0f, 0.0f));
                        world = glm::scale(world, glm::vec3(cube.item.scale));
                        draw(cube.material.view(), world);
                    }
                }
            });
    });

    if (!single_ground_material.get()->setTexture(
            0, single_shadow_map) ||
        !single_cube_material.get()->setTexture(0, single_shadow_map)) {
        std::fprintf(stderr, "setTexture (single shadow map) failed\n");
        return 1;
    }

    const std::array<uint32_t, kCascadeCount> cascade_bindings = {0, 7, 8};
    for (uint32_t i = 0; i < kCascadeCount; ++i) {
        if (!cascade_ground_material.get()->setTexture(
                cascade_bindings[i], cascade_shadow_maps[i])) {
            std::fprintf(stderr, "setTexture (cascade shadow) failed\n");
            return 1;
        }
        for (const CascadeItem& cube : cascade_cubes) {
            if (!cube.material.get()->setTexture(
                    cascade_bindings[i], cascade_shadow_maps[i])) {
                std::fprintf(stderr, "setTexture (cascade shadow) failed\n");
                return 1;
            }
        }
    }

    std::printf("mode: %s (1=single, 2=cascaded)\n", modeName(mode));

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::Num1).pressed) {
                mode = Mode::Single;
                std::printf("mode: %s\n", modeName(mode));
            }
            if (window.keyState(loom::Key::Num2).pressed) {
                mode = Mode::Cascaded;
                std::printf("mode: %s\n", modeName(mode));
            }

            const float time = context.frameParams().time_seconds;
            const float aspect =
                static_cast<float>(window.width()) / window.height();

            if (mode == Mode::Single) {
                camera.setPerspective(50.0f, aspect, 0.1f, 100.0f);
                camera.lookAt(glm::vec3(0.0f, 3.4f, 9.0f),
                              glm::vec3(0.0f, -0.2f, 0.0f),
                              glm::vec3(0.0f, 1.0f, 0.0f));

                glm::mat4 ground = glm::translate(
                    glm::mat4(1.0f), glm::vec3(0.0f, -1.3f, 0.0f));
                ground = glm::scale(ground, glm::vec3(12.0f, 0.1f, 12.0f));
                renderer.draw(mesh, single_ground_material, ground);

                for (size_t index = 0; index < single_cubes.size();
                     ++index) {
                    const SceneItem& item = single_cubes[index];
                    glm::mat4 world = glm::translate(
                        glm::mat4(1.0f), item.position);
                    world = glm::rotate(
                        world,
                        time * item.spin + static_cast<float>(index) * 0.4f,
                        glm::vec3(0.0f, 1.0f, 0.0f));
                    world = glm::scale(world, glm::vec3(item.scale));
                    renderer.draw(mesh, single_cube_material, world);
                }
            } else {
                const float orbit = 0.22f * std::sin(time * 0.12f);
                camera.setPerspective(45.0f, aspect, kNearPlane, kFarPlane);
                camera.lookAt(
                    glm::vec3(std::sin(orbit) * 22.0f, 8.0f,
                              std::cos(orbit) * 22.0f),
                    glm::vec3(0.0f, 0.5f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));

                const glm::mat4 inverse_view_projection =
                    glm::inverse(camera.viewProjection());
                const std::array<float, kCascadeCount + 1> split_depths = {
                    kNearPlane, kSplit1, kSplit2, kFarPlane};
                std::array<glm::mat4, kCascadeCount> light_matrices;
                for (uint32_t i = 0; i < kCascadeCount; ++i) {
                    light_matrices[i] = cascadeMatrix(
                        inverse_view_projection, cascade_light_direction,
                        split_depths[i], split_depths[i + 1]);
                    const std::span<const glm::mat4> light_span(
                        &light_matrices[i], 1);
                    (void)cascade_shadow_materials[i].get()->setUniform(
                        2, std::as_bytes(light_span));
                }

                const glm::mat4 view_projection =
                    camera.viewProjection();
                const std::span<const glm::mat4> vp_span(
                    &view_projection, 1);
                const std::span<const glm::mat4> cascades_span(
                    light_matrices.data(), light_matrices.size());
                const glm::vec4 splits(
                    kNearPlane, kSplit1, kSplit2, kFarPlane);
                const std::span<const glm::vec4> splits_span(&splits, 1);
                const glm::vec4 camera_position(camera.position(), 1.0f);
                const std::span<const glm::vec4> camera_span(
                    &camera_position, 1);

                const auto update_material =
                    [&](loom::MaterialHandle material,
                        const glm::mat4& world) {
                        const std::span<const glm::mat4> world_span(
                            &world, 1);
                        (void)material.get()->setUniform(
                            1, std::as_bytes(world_span));
                        (void)material.get()->setUniform(
                            2, std::as_bytes(vp_span));
                        (void)material.get()->setUniform(
                            3, std::as_bytes(cascades_span));
                        (void)material.get()->setUniform(
                            4, std::as_bytes(splits_span));
                        (void)material.get()->setUniform(
                            5, std::as_bytes(camera_span));
                    };

                glm::mat4 ground = glm::translate(
                    glm::mat4(1.0f), glm::vec3(0.0f, -1.3f, 0.0f));
                ground = glm::scale(ground, glm::vec3(38.0f, 0.1f, 38.0f));
                update_material(cascade_ground_material.view(), ground);
                renderer.draw(mesh, cascade_ground_material, ground);

                for (size_t index = 0; index < cascade_cubes.size();
                     ++index) {
                    CascadeItem& cube = cascade_cubes[index];
                    glm::mat4 world = glm::translate(
                        glm::mat4(1.0f), cube.item.position);
                    world = glm::rotate(
                        world,
                        time * cube.item.spin +
                            static_cast<float>(index) * 0.4f,
                        glm::vec3(0.0f, 1.0f, 0.0f));
                    world = glm::scale(world, glm::vec3(cube.item.scale));
                    update_material(cube.material.view(), world);
                    renderer.draw(mesh, cube.material, world);
                }
            }

            return true;
        });
}
