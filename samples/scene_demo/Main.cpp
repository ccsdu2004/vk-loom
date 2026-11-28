#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/input/Input.h>
#include <loom_ext/manipulator/CameraManipulator.h>
#include <loom_ext/scene/Scene.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_SCENE_DEMO_SHADER_DIR
#define LOOM_SCENE_DEMO_SHADER_DIR "shaders"
#endif

#ifndef LOOM_TEXT_SHADER_DIR
#define LOOM_TEXT_SHADER_DIR "shaders"
#endif

#ifndef LOOM_SHOWCASE_DEFAULT
#define LOOM_SHOWCASE_DEFAULT 0
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;

std::string shader(const char* name) {
    return std::string(LOOM_SCENE_DEMO_SHADER_DIR) + "/" + name;
}

loom::scene::Transform localTransform(glm::dvec3 translation,
                                      glm::dquat rotation,
                                      glm::dvec3 scale) {
    loom::scene::Transform transform;
    transform.translation = translation;
    transform.rotation = rotation;
    transform.scale = scale;
    return transform;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    bool showcase = LOOM_SHOWCASE_DEFAULT != 0;
    CLI::App app{"Loom complex Scene hierarchy demo"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_flag("--showcase", showcase,
                 "Cinematic camera walkthrough for the showcase sample");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Complex Scene",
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

    auto make_mesh = [&](auto data) -> loom::MeshOwner {
        if (!data) {
            std::fprintf(stderr, "geometry failed: %s\n",
                         data.error().message.c_str());
            return {};
        }
        auto mesh = renderer.createMesh(std::move(*data));
        if (!mesh) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh.error().message.c_str());
            return {};
        }
        return std::move(*mesh);
    };

    loom::MeshOwner sphere = make_mesh(loom::geometry::makeSphere(
        loom::geometry::SphereOptions{.radius = 1.0f, .segments = 40,
                                      .rings = 20}));
    loom::MeshOwner cube = make_mesh(loom::geometry::makeCube(
        loom::geometry::CubeOptions{}));
    loom::MeshOwner torus = make_mesh(loom::geometry::makeTorus(
        loom::geometry::TorusOptions{.major_radius = 1.0f,
                                     .minor_radius = 0.08f,
                                     .major_segments = 64,
                                     .minor_segments = 12}));
    if (!sphere || !cube || !torus) {
        return 1;
    }

    std::vector<loom::MaterialOwner> materials;
    bool material_error = false;
    const auto add_material = [&](glm::vec4 tint) -> loom::MaterialHandle {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader("scene.vert.spv"),
            .fragment_shader = shader("scene.frag.spv"),
            .uniform_buffers =
                {
                    {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                    {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                    {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                },
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         material.error().message.c_str());
            material_error = true;
            return {};
        }
        const std::span<const glm::vec4> tint_span(&tint, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint_span));
        materials.push_back(std::move(*material));
        return materials.back().view();
    };

    const loom::MaterialHandle sun_material =
        add_material(glm::vec4(1.0f, 0.72f, 0.28f, 1.0f));
    const loom::MaterialHandle planet_materials[4] = {
        add_material(glm::vec4(0.84f, 0.32f, 0.22f, 1.0f)),
        add_material(glm::vec4(0.28f, 0.62f, 0.95f, 1.0f)),
        add_material(glm::vec4(0.35f, 0.82f, 0.5f, 1.0f)),
        add_material(glm::vec4(0.78f, 0.55f, 0.95f, 1.0f)),
    };
    const loom::MaterialHandle ring_material =
        add_material(glm::vec4(0.72f, 0.78f, 0.9f, 1.0f));
    const loom::MaterialHandle moon_material =
        add_material(glm::vec4(0.78f, 0.8f, 0.86f, 1.0f));
    const loom::MaterialHandle hidden_material =
        add_material(glm::vec4(0.95f, 0.42f, 0.72f, 1.0f));
    if (material_error) {
        return 1;
    }

    loom::scene::Scene scene;
    const auto root = scene.create();
    if (root == loom::scene::kInvalidEntity) {
        return 1;
    }

    const auto add_node =
        [&](loom::scene::Entity parent, loom::MeshHandle mesh,
            loom::MaterialHandle material, const loom::BoundingBox& bounds,
            const loom::scene::Transform& transform, uint32_t layer_mask)
        -> loom::scene::Entity {
        const auto entity = scene.createChild(parent);
        if (entity == loom::scene::kInvalidEntity) {
            return entity;
        }
        scene.setTransform(entity, transform);
        loom::scene::MeshRenderer renderer_data;
        renderer_data.mesh = mesh;
        renderer_data.material = material;
        renderer_data.local_bounds = bounds;
        renderer_data.layer_mask = layer_mask;
        scene.setMeshRenderer(entity, renderer_data);
        return entity;
    };

    struct OrbitNode {
        loom::scene::Entity entity = loom::scene::kInvalidEntity;
        double speed = 0.0;
        double phase = 0.0;
    };
    struct SpinNode {
        loom::scene::Entity entity = loom::scene::kInvalidEntity;
        double speed = 0.0;
    };
    std::vector<OrbitNode> orbits;
    std::vector<SpinNode> spins;

    const auto sun = add_node(
        root, sphere.view(), sun_material, sphere.get()->localBounds(),
        localTransform(glm::dvec3(0.0), glm::dquat(1.0, 0.0, 0.0, 0.0),
                       glm::dvec3(1.25)),
        1);
    spins.push_back({sun, 0.25});

    const double distances[4] = {3.0, 5.1, 7.4, 9.7};
    const double radii[4] = {0.42, 0.68, 0.56, 0.34};
    const double speeds[4] = {0.62, 0.41, 0.29, 0.2};
    for (int index = 0; index < 4; ++index) {
        const auto orbit = scene.createChild(root);
        scene.setTransform(orbit, loom::scene::Transform{});
        orbits.push_back({orbit, speeds[index],
                          static_cast<double>(index) * 0.9});

        const auto planet = add_node(
            orbit, sphere.view(), planet_materials[index],
            sphere.get()->localBounds(),
            localTransform(glm::dvec3(distances[index], 0.0, 0.0),
                           glm::dquat(1.0, 0.0, 0.0, 0.0),
                           glm::dvec3(radii[index])),
            2);
        spins.push_back({planet, 0.8 + 0.2 * index});

        if (index == 1 || index == 3) {
            const auto ring = add_node(
                planet, torus.view(), ring_material,
                torus.get()->localBounds(),
                localTransform(
                    glm::dvec3(0.0),
                    glm::angleAxis(kPi * 0.5, glm::dvec3(1.0, 0.0, 0.0)),
                    glm::dvec3(radii[index] * 1.9, 1.0,
                               radii[index] * 1.9)),
                2);
            spins.push_back({ring, 0.35});
        }

        const auto moon_orbit = scene.createChild(planet);
        scene.setTransform(moon_orbit, loom::scene::Transform{});
        orbits.push_back({moon_orbit, 1.4 + 0.25 * index,
                          0.4 + 0.7 * index});
        const auto moon = add_node(
            moon_orbit, sphere.view(), moon_material,
            sphere.get()->localBounds(),
            localTransform(glm::dvec3(radii[index] * 2.2, 0.0, 0.0),
                           glm::dquat(1.0, 0.0, 0.0, 0.0),
                           glm::dvec3(radii[index] * 0.28)),
            2);
        spins.push_back({moon, 1.6});
    }

    const auto hidden_group = scene.createChild(root);
    scene.setTransform(
        hidden_group,
        localTransform(glm::dvec3(0.0, 4.2, 0.0),
                       glm::dquat(1.0, 0.0, 0.0, 0.0),
                       glm::dvec3(1.0)));
    for (int index = 0; index < 5; ++index) {
        add_node(
            hidden_group, cube.view(), hidden_material,
            cube.get()->localBounds(),
            localTransform(glm::dvec3((index - 2) * 0.7, 0.0, 0.0),
                           glm::angleAxis(index * 0.4,
                                          glm::dvec3(0.0, 1.0, 0.0)),
                           glm::dvec3(0.22)),
            4);
    }

    scene.updateWorldTransforms();

    loom::input::ActionMap actions;
    actions.bindKey("toggle.hidden", loom::Key::H);
    actions.bindKey("toggle.layer", loom::Key::L);

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    loom::manipulator::OrbitCameraManipulator camera_manipulator;
    camera_manipulator.setTarget(glm::dvec3(0.0));
    camera_manipulator.setDistance(18.0);
    camera_manipulator.setDistanceLimits(4.0, 40.0);
    camera_manipulator.setYawPitch(0.0, 0.42);
    camera_manipulator.apply(camera);
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Complex Scene",
            "Keys: H toggle hidden subtree | L sun layer only",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    std::vector<loom::RenderItem> visible_items;
    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                for (const loom::RenderItem& item : visible_items) {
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

    bool hidden_visible = true;
    bool layer_only = false;

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (actions.state("toggle.hidden", window) ==
                loom::input::ActionState::Pressed) {
                hidden_visible = !hidden_visible;
                scene.setVisible(hidden_group, hidden_visible);
            }
            if (actions.state("toggle.layer", window) ==
                loom::input::ActionState::Pressed) {
                layer_only = !layer_only;
            }

            const float time = context.frameParams().time_seconds;
            const auto set_rotation =
                [&](loom::scene::Entity entity, const glm::dquat& rotation) {
                    if (auto* transform = scene.transform(entity)) {
                        auto next = *transform;
                        next.rotation = rotation;
                        scene.setTransform(entity, next);
                    }
                };

            for (const OrbitNode& orbit : orbits) {
                set_rotation(
                    orbit.entity,
                    glm::angleAxis(
                        orbit.phase + static_cast<double>(time) * orbit.speed,
                        glm::dvec3(0.0, 1.0, 0.0)));
            }
            for (const SpinNode& spin : spins) {
                set_rotation(
                    spin.entity,
                    glm::angleAxis(
                        static_cast<double>(time) * spin.speed,
                        glm::dvec3(0.0, 1.0, 0.0)));
            }

            scene.updateWorldTransforms();

            if (showcase) {
                camera_manipulator.setDistance(
                    14.0 + 4.0 * std::sin(static_cast<double>(time) * 0.17));
                camera_manipulator.setYawPitch(
                    static_cast<double>(time) * 0.16,
                    0.34 + 0.18 * std::sin(static_cast<double>(time) * 0.23));
            } else {
                camera_manipulator.setYawPitch(
                    0.18 * std::sin(static_cast<double>(time) * 0.12),
                    0.42 + 0.08 * std::sin(static_cast<double>(time) * 0.19));
            }
            camera_manipulator.apply(camera);

            loom::scene::RenderItemFilter filter;
            filter.use_layer_mask = layer_only;
            filter.layer_mask = 1;
            visible_items.clear();
            scene.extractRenderItems(visible_items, glm::dvec3(0.0),
                                     filter);

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            for (const loom::RenderItem& item : visible_items) {
                if (!item.material) {
                    continue;
                }
                const std::span<const glm::mat4> world_span(
                    &item.world_transform, 1);
                (void)item.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)item.material.get()->setUniform(
                    2, std::as_bytes(view_projection_span));
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}

