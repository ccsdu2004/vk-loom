#include <loom/Loom.h>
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

namespace {

constexpr float kPi = 3.14159265359f;
constexpr uint32_t kLightCount = 4;

loom::MeshData makeSphere(uint32_t stacks, uint32_t slices, float radius) {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    positions.reserve((stacks + 1) * (slices + 1));
    normals.reserve((stacks + 1) * (slices + 1));

    for (uint32_t stack = 0; stack <= stacks; ++stack) {
        const float phi =
            kPi * static_cast<float>(stack) / static_cast<float>(stacks);
        for (uint32_t slice = 0; slice <= slices; ++slice) {
            const float theta =
                2.0f * kPi * static_cast<float>(slice) /
                static_cast<float>(slices);
            const glm::vec3 normal(
                std::sin(phi) * std::cos(theta), std::cos(phi),
                std::sin(phi) * std::sin(theta));
            normals.push_back(normal);
            positions.push_back(normal * radius);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(stacks * slices * 6);
    for (uint32_t stack = 0; stack < stacks; ++stack) {
        for (uint32_t slice = 0; slice < slices; ++slice) {
            const uint32_t a = stack * (slices + 1) + slice;
            const uint32_t b = a + slices + 1;
            const uint32_t c = b + 1;
            const uint32_t d = a + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    loom::MeshData mesh = loom::mesh_data::fromPositionsNormals(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals));
    mesh.indices = std::move(indices);
    return mesh;
}

struct LightUniforms {
    std::array<glm::vec4, kLightCount> positions;
    std::array<glm::vec4, kLightCount> colors;
};

struct LitObject {
    glm::vec3 position;
    glm::vec3 albedo;
    loom::MaterialOwner material;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom point_lights sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Point Lights",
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
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 3.0f, 8.0f), glm::vec3(0.0f, 0.9f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto sphere_result = renderer.createMesh(makeSphere(32, 64, 0.8f));
    if (!sphere_result) {
        std::fprintf(stderr, "createMesh (sphere) failed: %s\n",
                     sphere_result.error().message.c_str());
        return 1;
    }
    auto sphere = std::move(*sphere_result);

    auto cube_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    if (!cube_result) {
        std::fprintf(stderr, "createMesh (cube) failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    const auto create_lit_material = [&](const glm::vec3& albedo) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_POINT_LIGHTS_SHADER_DIR) + "/lit.vert.spv",
            .fragment_shader =
                std::string(LOOM_POINT_LIGHTS_SHADER_DIR) + "/lit.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(LightUniforms))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))},
                {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial (lit) failed: %s\n",
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const glm::vec4 tint(albedo, 1.0f);
        const std::span<const glm::vec4> tint_span(&tint, 1);
        (void)created->get()->setUniform(4, std::as_bytes(tint_span));
        return std::move(*created);
    };

    const auto create_marker_material = [&](const glm::vec4& color) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_POINT_LIGHTS_SHADER_DIR) +
                "/marker.vert.spv",
            .fragment_shader =
                std::string(LOOM_POINT_LIGHTS_SHADER_DIR) +
                "/marker.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial (marker) failed: %s\n",
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> color_span(&color, 1);
        (void)created->get()->setUniform(3, std::as_bytes(color_span));
        return std::move(*created);
    };

    std::vector<LitObject> spheres;
    spheres.push_back(
        LitObject{{-2.2f, 0.8f, 0.0f}, {0.9f, 0.24f, 0.20f}, {}});
    spheres.push_back(
        LitObject{{0.0f, 0.8f, 0.0f}, {0.24f, 0.70f, 0.34f}, {}});
    spheres.push_back(
        LitObject{{2.2f, 0.8f, 0.0f}, {0.22f, 0.44f, 0.95f}, {}});
    for (LitObject& object : spheres) {
        object.material = create_lit_material(object.albedo);
        if (!object.material) {
            return 1;
        }
    }

    auto ground_material =
        create_lit_material(glm::vec3(0.20f, 0.21f, 0.25f));
    if (!ground_material) {
        return 1;
    }

    const std::array<glm::vec4, kLightCount> marker_colors = {
        glm::vec4(1.0f, 0.45f, 0.18f, 1.0f),
        glm::vec4(0.25f, 0.55f, 1.0f, 1.0f),
        glm::vec4(1.0f, 0.22f, 0.85f, 1.0f),
        glm::vec4(0.25f, 1.0f, 0.42f, 1.0f),
    };
    const std::array<glm::vec4, kLightCount> light_colors = {
        glm::vec4(3.2f, 1.35f, 0.55f, 1.0f),
        glm::vec4(0.55f, 1.35f, 3.2f, 1.0f),
        glm::vec4(2.7f, 0.55f, 2.2f, 1.0f),
        glm::vec4(0.55f, 2.9f, 1.05f, 1.0f),
    };
    std::array<loom::MaterialOwner, kLightCount> marker_materials;
    for (uint32_t i = 0; i < kLightCount; ++i) {
        marker_materials[i] = create_marker_material(marker_colors[i]);
        if (!marker_materials[i]) {
            return 1;
        }
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Point Lights",
            "Test: four orbiting lights affect diffuse and specular",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    LightUniforms lights{};
    for (uint32_t i = 0; i < kLightCount; ++i) {
        lights.colors[i] = light_colors[i];
    }

    renderer.graph().clear();
    renderer.graph().addPass("point_lights", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw = [&](const loom::Mesh& mesh,
                                      loom::MaterialHandle material,
                                      const glm::mat4& world) {
                    command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(material, mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };

                glm::mat4 ground = glm::translate(
                    glm::mat4(1.0f), glm::vec3(0.0f, -0.05f, 0.0f));
                ground = glm::scale(ground, glm::vec3(20.0f, 0.1f, 20.0f));
                draw(*cube.get(), ground_material.view(), ground);

                for (const LitObject& object : spheres) {
                    const glm::mat4 world =
                        glm::translate(glm::mat4(1.0f), object.position);
                    draw(*sphere.get(), object.material.view(), world);
                }

                for (uint32_t i = 0; i < kLightCount; ++i) {
                    glm::mat4 marker = glm::translate(
                        glm::mat4(1.0f), glm::vec3(lights.positions[i]));
                    marker = glm::scale(marker, glm::vec3(0.10f));
                    draw(*cube.get(), marker_materials[i].view(), marker);
                }

                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.20f * std::sin(time * 0.20f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 8.0f, 3.0f,
                          std::cos(orbit) * 8.0f),
                glm::vec3(0.0f, 0.9f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            for (uint32_t i = 0; i < kLightCount; ++i) {
                const float angle =
                    time * 0.45f +
                    static_cast<float>(i) * (2.0f * kPi / kLightCount);
                const float radius = 3.2f + 0.4f * std::sin(time * 0.8f + i);
                lights.positions[i] = glm::vec4(
                    std::cos(angle) * radius,
                    0.9f + 0.9f *
                               std::sin(time * 0.7f + static_cast<float>(i) *
                                                            1.3f),
                    std::sin(angle) * radius * 0.7f + 0.6f, 1.0f);
            }

            const std::span<const glm::vec4> light_span(
                lights.positions.data(), 2 * kLightCount);
            const auto update_lit = [&](loom::MaterialHandle material) {
                (void)material.get()->setUniform(
                    2, std::as_bytes(vp_span));
                (void)material.get()->setUniform(
                    3, std::as_bytes(light_span));
                (void)material.get()->setUniform(
                    5, std::as_bytes(camera_span));
            };

            const auto update_world = [&](loom::MaterialHandle material,
                                          const glm::mat4& world) {
                const std::span<const glm::mat4> world_span(&world, 1);
                (void)material.get()->setUniform(
                    1, std::as_bytes(world_span));
            };

            glm::mat4 ground = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -0.05f, 0.0f));
            ground = glm::scale(ground, glm::vec3(20.0f, 0.1f, 20.0f));
            update_world(ground_material.view(), ground);
            update_lit(ground_material.view());

            for (const LitObject& object : spheres) {
                const glm::mat4 world =
                    glm::translate(glm::mat4(1.0f), object.position);
                update_world(object.material.view(), world);
                update_lit(object.material.view());
            }
            for (uint32_t i = 0; i < kLightCount; ++i) {
                glm::mat4 marker = glm::translate(
                    glm::mat4(1.0f), glm::vec3(lights.positions[i]));
                marker = glm::scale(marker, glm::vec3(0.10f));
                update_world(marker_materials[i].view(), marker);
                (void)marker_materials[i].get()->setUniform(
                    2, std::as_bytes(vp_span));
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
