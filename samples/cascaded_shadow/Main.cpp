#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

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

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom cascaded_shadow sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Cascaded Shadow",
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
        45.0f, static_cast<float>(window.width()) / window.height(),
        kNearPlane, kFarPlane);
    camera.lookAt(glm::vec3(0.0f, 8.0f, 22.0f), glm::vec3(0.0f, 0.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    const glm::vec3 light_direction =
        glm::normalize(glm::vec3(-0.55f, -1.0f, -0.35f));

    auto shadow_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_CASCADE_SHADER_DIR) + "/shadow.vert.spv",
        .fragment_shader =
            std::string(LOOM_CASCADE_SHADER_DIR) + "/shadow.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!shadow_material_result) {
        std::fprintf(stderr, "createMaterial (shadow) failed: %s\n",
                     shadow_material_result.error().message.c_str());
        return 1;
    }
    std::array<loom::MaterialOwner, kCascadeCount> shadow_materials;
    shadow_materials[0] = std::move(*shadow_material_result);
    for (uint32_t i = 1; i < kCascadeCount; ++i) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_CASCADE_SHADER_DIR) + "/shadow.vert.spv",
            .fragment_shader =
                std::string(LOOM_CASCADE_SHADER_DIR) + "/shadow.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (shadow) failed: %s\n",
                         material.error().message.c_str());
            return 1;
        }
        shadow_materials[i] = std::move(*material);
    }

    loom::SamplerDesc shadow_sampler;
    shadow_sampler.min_filter = loom::FilterMode::Nearest;
    shadow_sampler.mag_filter = loom::FilterMode::Nearest;
    shadow_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    shadow_sampler.address_u = loom::AddressMode::ClampToEdge;
    shadow_sampler.address_v = loom::AddressMode::ClampToEdge;

    struct SceneItem {
        glm::vec3          position;
        float              scale;
        float              spin;
        loom::MaterialOwner material;
    };

    const auto create_scene_material = [&](glm::vec4 color) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_CASCADE_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_CASCADE_SHADER_DIR) + "/scene.frag.spv",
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
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)material->get()->setUniform(6, std::as_bytes(tint));
        return std::move(*material);
    };

    loom::MaterialOwner ground_material =
        create_scene_material(glm::vec4(0.42f, 0.45f, 0.50f, 1.0f));
    if (!ground_material) {
        return 1;
    }

    const std::array<glm::vec4, 3> palette = {
        glm::vec4(0.92f, 0.50f, 0.22f, 1.0f),
        glm::vec4(0.24f, 0.62f, 0.90f, 1.0f),
        glm::vec4(0.42f, 0.80f, 0.38f, 1.0f),
    };
    const std::array<glm::vec3, 8> cube_positions = {
        glm::vec3(-10.0f, -0.45f, -7.0f),
        glm::vec3(-6.0f, -0.45f, 5.0f),
        glm::vec3(-1.0f, -0.20f, -2.0f),
        glm::vec3(4.0f, -0.45f, 6.0f),
        glm::vec3(9.0f, -0.45f, -5.0f),
        glm::vec3(12.0f, -0.45f, 3.0f),
        glm::vec3(0.0f, -0.45f, 10.0f),
        glm::vec3(6.0f, -0.45f, -10.0f),
    };
    const std::array<float, 8> cube_scales = {
        1.6f, 1.3f, 2.0f, 1.5f, 1.7f, 1.2f, 1.4f, 1.1f};
    const std::array<float, 8> cube_spins = {
        0.24f, -0.36f, 0.18f, 0.42f, -0.28f, 0.34f, -0.22f, 0.48f};

    std::vector<SceneItem> cubes;
    cubes.reserve(cube_positions.size());
    for (size_t i = 0; i < cube_positions.size(); ++i) {
        cubes.push_back(SceneItem{
            cube_positions[i], cube_scales[i], cube_spins[i],
            create_scene_material(palette[i % palette.size()])});
        if (!cubes.back().material) {
            return 1;
        }
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Cascaded Shadow",
            "Test: near, mid and far cascades cast stable shadows",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    std::array<loom::TextureHandle, kCascadeCount> shadow_maps{};
    renderer.graph().clear();
    for (uint32_t i = 0; i < kCascadeCount; ++i) {
        const std::string name = "shadow" + std::to_string(i);
        renderer.graph().addPass(
            name, [&, i, name](loom::PassBuilder& builder) {
                shadow_maps[i] = builder.createDepth(
                    name, loom::DepthDesc{
                              .format = loom::DepthFormat::D32,
                              .width = 1024,
                              .height = 1024,
                          });
                builder.write(loom::ResourceHandle{shadow_maps[i]});
                builder.submitItems(shadow_materials[i].view());
            });
    }
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        for (const loom::TextureHandle shadow_map : shadow_maps) {
            builder.read(loom::ResourceHandle{shadow_map});
        }
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());

                const auto draw = [&](loom::MaterialHandle material) {
                    command_buffer.bindMaterial(
                        material, draw_mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(draw_mesh.indexCount()));
                };

                glm::mat4 ground = glm::translate(
                    glm::mat4(1.0f), glm::vec3(0.0f, -1.3f, 0.0f));
                ground = glm::scale(ground, glm::vec3(38.0f, 0.1f, 38.0f));
                draw(ground_material.view());

                for (const SceneItem& cube : cubes) {
                    draw(cube.material.view());
                }
                hud.draw(command_buffer);
            });
    });

    const std::array<uint32_t, kCascadeCount> shadow_bindings = {0, 7, 8};
    for (uint32_t i = 0; i < kCascadeCount; ++i) {
        if (!ground_material.get()->setTexture(
                shadow_bindings[i], shadow_maps[i])) {
            std::fprintf(stderr, "setTexture (shadow) failed\n");
            return 1;
        }
        for (const SceneItem& cube : cubes) {
            if (!cube.material.get()->setTexture(
                    shadow_bindings[i], shadow_maps[i])) {
                std::fprintf(stderr, "setTexture (shadow) failed\n");
                return 1;
            }
        }
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.22f * std::sin(time * 0.12f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(),
                kNearPlane, kFarPlane);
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
                    inverse_view_projection, light_direction,
                    split_depths[i], split_depths[i + 1]);
                const std::span<const glm::mat4> light_span(
                    &light_matrices[i], 1);
                (void)shadow_materials[i].get()->setUniform(
                    2, std::as_bytes(light_span));
            }

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const std::span<const glm::mat4> cascades_span(
                light_matrices.data(), light_matrices.size());
            const glm::vec4 splits(kNearPlane, kSplit1, kSplit2, kFarPlane);
            const std::span<const glm::vec4> splits_span(&splits, 1);
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            const auto update_material =
                [&](loom::MaterialHandle material, const glm::mat4& world) {
                    const std::span<const glm::mat4> world_span(&world, 1);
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
            update_material(ground_material.view(), ground);
            renderer.draw(mesh, ground_material, ground);

            for (size_t index = 0; index < cubes.size(); ++index) {
                SceneItem& item = cubes[index];
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), item.position);
                world = glm::rotate(
                    world, time * item.spin + static_cast<float>(index) * 0.4f,
                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = glm::scale(world, glm::vec3(item.scale));
                update_material(item.material.view(), world);
                renderer.draw(mesh, item.material, world);
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
