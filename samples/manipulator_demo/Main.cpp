#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/input/Input.h>
#include <loom_ext/manipulator/Manipulator.h>
#include <loom_ext/scene/Scene.h>
#include <loom_ext/world/Terrain.h>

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

struct DrawnEntity {
    loom::scene::Entity entity = loom::scene::kInvalidEntity;
    loom::MaterialOwner material;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string world_kind = "cube";
    CLI::App app{"Loom manipulator_demo sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--world", world_kind,
                   "Subject: cube, terrain or sphere (cube-sphere)")
        ->check(CLI::IsMember({"cube", "terrain", "sphere"}));
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Manipulator",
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

    auto cube_result =
        renderer.createMesh(loom::geometry::makeCube());
    if (!cube_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    const auto create_material = [&](glm::vec4 tint) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_MANIPULATOR_SHADER_DIR) + "/object.vert.spv",
            .fragment_shader =
                std::string(LOOM_MANIPULATOR_SHADER_DIR) + "/object.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint_span(&tint, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint_span));
        return std::move(*material);
    };

    loom::scene::Scene scene;

    loom::MaterialOwner ground_material;
    if (world_kind == "cube") {
        ground_material = create_material(glm::vec4(0.24f, 0.26f, 0.30f, 1.0f));
    }
    loom::MaterialOwner subject_material =
        create_material(glm::vec4(0.95f, 0.52f, 0.22f, 1.0f));
    if (!subject_material ||
        (world_kind == "cube" && !ground_material)) {
        return 1;
    }

    if (world_kind == "cube") {
        const auto ground = scene.create();
        loom::scene::Transform ground_transform;
        ground_transform.translation = glm::dvec3(0.0, -1.0, 0.0);
        ground_transform.scale = glm::dvec3(20.0, 0.1, 20.0);
        scene.setTransform(ground, ground_transform);
        loom::scene::MeshRenderer ground_mesh;
        ground_mesh.mesh = cube.view();
        ground_mesh.material = ground_material.view();
        ground_mesh.local_bounds = cube.get()->localBounds();
        scene.setMeshRenderer(ground, ground_mesh);
    }

    loom::MeshOwner subject_mesh_owner;
    if (world_kind == "terrain") {
        const auto field = loom::world::HeightField::generate(
            glm::dvec3(-8.0, 0.0, -8.0), 0.5, 33, 33,
            [](double x, double z) {
                return 0.55 * std::sin(x * 0.55) * std::cos(z * 0.45) +
                       0.3 * std::sin(x * 0.2 + z * 0.3);
            });
        auto built = renderer.createMesh(loom::world::buildTerrainChunk(
            field,
            loom::world::TerrainChunkDesc{
                .start_x = 0,
                .start_z = 0,
                .segments_x = 32,
                .segments_z = 32,
                .skirt_depth = 0.25,
            },
            glm::dvec3(0.0)));
        if (!built) {
            std::fprintf(stderr, "createMesh (terrain) failed: %s\n",
                         built.error().message.c_str());
            return 1;
        }
        subject_mesh_owner = std::move(*built);
    } else if (world_kind == "sphere") {
        const loom::world::SphereHeightFunction height =
            [](const glm::dvec3& direction) {
                return 0.06 * std::sin(direction.x * 6.0) +
                       0.04 * std::cos(direction.y * 8.0) +
                       0.03 * std::sin(direction.z * 7.0);
            };
        auto built = renderer.createMesh(loom::world::buildCubeSphere(
            loom::world::CubeSphereDesc{
                .segments = 24,
                .radius = 2.0,
                .height_scale = 0.12,
            },
            height));
        if (!built) {
            std::fprintf(stderr, "createMesh (sphere) failed: %s\n",
                         built.error().message.c_str());
            return 1;
        }
        subject_mesh_owner = std::move(*built);
    }

    const auto subject = scene.create();
    loom::scene::Transform subject_transform;
    subject_transform.translation = glm::dvec3(0.0);
    subject_transform.scale = glm::dvec3(
        world_kind == "cube" ? 1.5 : 1.0);
    scene.setTransform(subject, subject_transform);
    loom::scene::MeshRenderer subject_mesh;
    subject_mesh.mesh = subject_mesh_owner ? subject_mesh_owner.view()
                                           : cube.view();
    subject_mesh.material = subject_material.view();
    subject_mesh.local_bounds = subject_mesh_owner
                                    ? subject_mesh_owner.get()->localBounds()
                                    : cube.get()->localBounds();
    scene.setMeshRenderer(subject, subject_mesh);

    loom::input::ActionMap actions;
    actions.bindKey("mode.translate", loom::Key::Num1);
    actions.bindKey("mode.rotate", loom::Key::Num2);
    actions.bindKey("mode.scale", loom::Key::Num3);
    actions.bindKey("mode.universal", loom::Key::Num4);
    actions.bindKey("mode.uniform_scale", loom::Key::Num5);

    loom::manipulator::Manipulator manipulator;
    loom::scene::Transform drag_start;
    bool dragging = false;
    const double handle_size = world_kind == "sphere" ? 3.0 : 2.0;
    const float camera_distance = world_kind == "sphere" ? 9.0f : 8.0f;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 3.0f, camera_distance),
                  glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    const std::string hud_test =
        "Test: 1-5 switch modes; drag the " + world_kind + " subject";
    if (!hud.initialize(
            renderer, "Manipulator", hud_test,
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("manipulator", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                std::vector<loom::RenderItem> items;
                scene.extractRenderItems(items, glm::dvec3(0.0));
                for (const loom::RenderItem& item : items) {
                    const loom::Mesh* mesh = item.mesh.get();
                    if (mesh == nullptr || !item.material) {
                        continue;
                    }
                    command_buffer.bindVertexBuffer(
                        0, mesh->vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh->indexBuffer());
                    command_buffer.bindMaterial(item.material,
                                                mesh->vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh->indexCount()));
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (actions.state("mode.translate", window) ==
                loom::input::ActionState::Pressed) {
                manipulator.setKind(loom::manipulator::Kind::Translate);
            }
            if (actions.state("mode.rotate", window) ==
                loom::input::ActionState::Pressed) {
                manipulator.setKind(loom::manipulator::Kind::Rotate);
            }
            if (actions.state("mode.scale", window) ==
                loom::input::ActionState::Pressed) {
                manipulator.setKind(loom::manipulator::Kind::Scale);
            }
            if (actions.state("mode.universal", window) ==
                loom::input::ActionState::Pressed) {
                manipulator.setKind(loom::manipulator::Kind::Universal);
            }
            if (actions.state("mode.uniform_scale", window) ==
                loom::input::ActionState::Pressed) {
                manipulator.setKind(loom::manipulator::Kind::UniformScale);
            }

            const loom::MouseState& mouse = window.mouseState();
            const glm::dvec2 screen(mouse.x, mouse.y);
            const glm::dvec2 viewport(window.width(), window.height());
            const auto ray = loom::manipulator::rayFromScreen(
                camera, screen, viewport);
            if (mouse.left.pressed && !dragging) {
                if (const loom::scene::Transform* transform =
                        scene.transform(subject)) {
                    drag_start = *transform;
                    dragging = manipulator.begin(ray, drag_start,
                                                 handle_size);
                }
            } else if (mouse.left.down && dragging) {
                const auto delta = manipulator.update(ray);
                loom::scene::Transform updated = drag_start;
                loom::manipulator::applyDelta(updated, delta);
                scene.setTransform(subject, updated);
            } else if (mouse.left.released && dragging) {
                manipulator.end();
                dragging = false;
            }

            const float time = context.frameParams().time_seconds;
            const float orbit = 0.14f * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * camera_distance, 3.0f,
                          std::cos(orbit) * camera_distance),
                glm::vec3(0.0f, 0.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));
            scene.updateWorldTransforms();

            const glm::mat4 vp = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&vp, 1);
            std::vector<loom::RenderItem> items;
            scene.extractRenderItems(items, glm::dvec3(0.0));
            for (const loom::RenderItem& item : items) {
                if (!item.material) {
                    continue;
                }
                const std::span<const glm::mat4> world_span(
                    &item.world_transform, 1);
                (void)item.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)item.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
