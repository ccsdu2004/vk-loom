#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom_ext/input/Input.h>
#include <loom_ext/manipulator/CameraManipulator.h>
#include <loom_ext/manipulator/DraggerCallback.h>
#include <loom_ext/manipulator/Draggers.h>
#include <loom_ext/manipulator/GizmoGeometry.h>
#include <loom_ext/manipulator/GizmoRenderer.h>
#include <loom_ext/manipulator/Ray.h>
#include <loom_ext/manipulator/PointerInfo.h>
#include <loom_ext/scene/Scene.h>
#include <loom_ext/world/Terrain.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr uint32_t kTextureWidth = 1024;
constexpr uint32_t kTextureHeight = 512;

struct DrawnEntity {
    loom::scene::Entity entity = loom::scene::kInvalidEntity;
    loom::MaterialOwner material;
};

loom::TextureOwner createEarthTexture(loom::Renderer& renderer) {
    std::vector<std::byte> pixels(
        static_cast<size_t>(kTextureWidth) * kTextureHeight * 4);
    for (uint32_t y = 0; y < kTextureHeight; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / kTextureHeight;
        const float lat = (v - 0.5f) * 3.14159265359f;
        for (uint32_t x = 0; x < kTextureWidth; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / kTextureWidth;
            const float lon = u * 6.28318530718f;
            const float noise =
                std::sin(lon * 2.7f + std::sin(lat * 4.1f) * 1.4f) *
                    0.42f +
                std::cos(lat * 7.3f + lon * 1.8f) * 0.28f +
                std::sin((lon + lat) * 11.0f) * 0.16f +
                std::cos(lat * 16.0f - lon * 3.0f) * 0.08f;
            const bool land = noise > 0.10f;
            glm::vec3 color;
            if (land) {
                const float green = 0.32f + 0.18f * (1.0f -
                                                     std::abs(lat) / 1.6f);
                color = glm::vec3(0.18f, green, 0.16f);
            } else {
                const float deep = 0.18f + 0.12f * (1.0f -
                                                    std::abs(lat) / 1.6f);
                color = glm::vec3(0.05f, 0.16f + deep * 0.4f, 0.42f);
            }
            float polar = std::clamp(
                (std::abs(lat) - 1.15f) / 0.23f, 0.0f, 1.0f);
            polar = polar * polar * (3.0f - 2.0f * polar);
            color = glm::mix(color, glm::vec3(0.86f, 0.92f, 0.98f),
                             polar);
            const size_t index = (static_cast<size_t>(y) * kTextureWidth + x) * 4;
            pixels[index + 0] = static_cast<std::byte>(
                static_cast<unsigned char>(std::min(1.0f, color.r) * 255.0f));
            pixels[index + 1] = static_cast<std::byte>(
                static_cast<unsigned char>(std::min(1.0f, color.g) * 255.0f));
            pixels[index + 2] = static_cast<std::byte>(
                static_cast<unsigned char>(std::min(1.0f, color.b) * 255.0f));
            pixels[index + 3] = std::byte{255};
        }
    }
    auto texture = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                          .width = kTextureWidth,
                          .height = kTextureHeight},
        std::span<const std::byte>(pixels));
    return texture ? std::move(*texture) : loom::TextureOwner{};
}

std::string earthShaderDir() {
    const std::filesystem::path local(LOOM_MANIPULATOR_SHADER_DIR);
    if (std::filesystem::exists(local / "earth.vert.spv") &&
        std::filesystem::exists(local / "earth.frag.spv")) {
        return local.string();
    }
    // earth is a sibling target in the same shader output root.
    return (local.parent_path() / "earth").string();
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string world_kind = "cube";
    CLI::App app{"Loom manipulator_demo sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--world", world_kind,
                   "Subject: cube, terrain, sphere (cube-sphere) or earth")
        ->check(CLI::IsMember({"cube", "terrain", "sphere", "earth"}));
    CLI11_PARSE(app, argc, argv);

    const bool is_earth = world_kind == "earth";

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

    loom::manipulator::GizmoRendererOptions gizmo_options;
    gizmo_options.shader_dir = LOOM_MANIPULATOR_SHADER_DIR;
    gizmo_options.thickness = 0.025f;
    auto gizmo_result =
        loom::manipulator::GizmoRenderer::create(renderer, gizmo_options);
    if (!gizmo_result) {
        std::fprintf(stderr, "GizmoRenderer::create failed: %s\n",
                     gizmo_result.error().message.c_str());
        return 1;
    }
    auto gizmo_renderer = std::move(*gizmo_result);

    auto cube_result = renderer.createMesh(std::move(
        *loom::geometry::makeCube(loom::geometry::CubeOptions{})));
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

    loom::TextureOwner earth_texture;
    loom::MaterialOwner earth_material;
    if (is_earth) {
        earth_texture = createEarthTexture(renderer);
        if (!earth_texture) {
            std::fprintf(stderr, "createTexture failed\n");
            return 1;
        }

        loom::SamplerDesc sampler;
        sampler.min_filter = loom::FilterMode::Linear;
        sampler.mag_filter = loom::FilterMode::Linear;
        sampler.address_u = loom::AddressMode::Repeat;
        sampler.address_v = loom::AddressMode::ClampToEdge;
        const std::string earth_shader_dir = earthShaderDir();
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = earth_shader_dir + "/earth.vert.spv",
            .fragment_shader = earth_shader_dir + "/earth.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .image_views = {{0, 1, sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (earth) failed: %s\n",
                         material.error().message.c_str());
            return 1;
        }
        earth_material = std::move(*material);
        if (auto bound =
                earth_material.get()->setTexture(0, earth_texture.view());
            !bound) {
            std::fprintf(stderr, "setTexture failed: %s\n",
                         bound.error().message.c_str());
            return 1;
        }
    }

    loom::scene::Scene scene;

    loom::MaterialOwner ground_material;
    if (world_kind == "cube") {
        ground_material = create_material(glm::vec4(0.24f, 0.26f, 0.30f, 1.0f));
    }
    loom::MaterialOwner subject_material;
    if (is_earth) {
        subject_material = std::move(earth_material);
    } else {
        subject_material = create_material(glm::vec4(0.95f, 0.52f, 0.22f, 1.0f));
    }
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
    } else if (is_earth) {
        auto built = renderer.createMesh(loom::world::buildCubeSphere(
            loom::world::CubeSphereDesc{
                .segments = 48,
                .radius = 1.5,
            }));
        if (!built) {
            std::fprintf(stderr, "createMesh (earth) failed: %s\n",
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
    if (is_earth) {
        subject_transform.rotation = glm::angleAxis(
            0.35, glm::dvec3(1.0, 0.0, 0.0));
    }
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

    const auto make_translate_dragger = [] {
        auto dragger = std::make_unique<loom::manipulator::CompositeDragger>();
        dragger->addDragger(std::make_unique<loom::manipulator::TranslateAxisDragger>(
            glm::dvec3(1.0, 0.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::TranslateAxisDragger>(
            glm::dvec3(0.0, 1.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::TranslateAxisDragger>(
            glm::dvec3(0.0, 0.0, 1.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::TranslatePlaneDragger>(
            glm::dvec3(0.0, 0.0, 1.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::TranslatePlaneDragger>(
            glm::dvec3(1.0, 0.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::TranslatePlaneDragger>(
            glm::dvec3(0.0, 1.0, 0.0)));
        return dragger;
    };
    const auto make_rotate_dragger = [] {
        auto dragger = std::make_unique<loom::manipulator::CompositeDragger>();
        dragger->addDragger(std::make_unique<loom::manipulator::RotateRingDragger>(
            glm::dvec3(1.0, 0.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::RotateRingDragger>(
            glm::dvec3(0.0, 1.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::RotateRingDragger>(
            glm::dvec3(0.0, 0.0, 1.0)));
        return dragger;
    };
    const auto make_scale_dragger = [] {
        auto dragger = std::make_unique<loom::manipulator::CompositeDragger>();
        dragger->addDragger(std::make_unique<loom::manipulator::ScaleAxisDragger>(
            glm::dvec3(1.0, 0.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::ScaleAxisDragger>(
            glm::dvec3(0.0, 1.0, 0.0)));
        dragger->addDragger(std::make_unique<loom::manipulator::ScaleAxisDragger>(
            glm::dvec3(0.0, 0.0, 1.0)));
        return dragger;
    };

    auto translate_dragger = make_translate_dragger();
    auto rotate_dragger = make_rotate_dragger();
    auto scale_dragger = make_scale_dragger();
    auto uniform_scale_dragger =
        std::make_unique<loom::manipulator::UniformScaleDragger>();
    auto free_dragger =
        std::make_unique<loom::manipulator::FreeTranslateDragger>();

    auto target_callback = std::make_shared<
        loom::manipulator::TransformTargetCallback>(&subject_transform);
    loom::manipulator::Dragger* draggers[] = {
        translate_dragger.get(), rotate_dragger.get(), scale_dragger.get(),
        uniform_scale_dragger.get(), free_dragger.get()};
    for (loom::manipulator::Dragger* dragger : draggers) {
        dragger->addCallback(target_callback);
    }

    loom::manipulator::Dragger* mode_dragger = translate_dragger.get();
    if (is_earth) {
        mode_dragger = rotate_dragger.get();
    }
    loom::manipulator::Dragger* drag_dragger = mode_dragger;
    bool dragging = false;
    bool drag_with_right = false;
    double last_time = 0.0;

    const double handle_size =
        (world_kind == "sphere" || is_earth) ? 3.0 : 2.0;
    const float camera_distance =
        is_earth ? 6.5f : (world_kind == "sphere" ? 9.0f : 8.0f);
    const float camera_height = is_earth ? 0.0f : 3.0f;
    const float orbit_amplitude = is_earth ? 0.12f : 0.14f;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    loom::manipulator::OrbitCameraManipulator camera_manipulator;
    const double camera_radius =
        std::sqrt(static_cast<double>(camera_distance) *
                      camera_distance +
                  static_cast<double>(camera_height) * camera_height);
    const double camera_pitch = std::atan2(
        static_cast<double>(camera_height), camera_distance);
    camera_manipulator.setTarget(glm::dvec3(0.0));
    camera_manipulator.setDistance(camera_radius);
    camera_manipulator.setDistanceLimits(0.5, 50.0);
    camera_manipulator.setYawPitch(0.0, camera_pitch);
    camera_manipulator.apply(camera);
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    const std::string hud_title =
        is_earth ? "Manipulator: Earth" : "Manipulator";
    const std::string hud_test =
        is_earth
            ? "Test: 1-5 switch modes; drag to rotate, right-drag to scale"
            : "Test: 1-5 switch modes; drag the " + world_kind + " subject";
    if (!hud.initialize(
            renderer, hud_title, hud_test,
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
                gizmo_renderer.draw(command_buffer);
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (!dragging) {
                if (actions.state("mode.translate", window) ==
                    loom::input::ActionState::Pressed) {
                    mode_dragger = translate_dragger.get();
                }
                if (actions.state("mode.rotate", window) ==
                    loom::input::ActionState::Pressed) {
                    mode_dragger = rotate_dragger.get();
                }
                if (actions.state("mode.scale", window) ==
                    loom::input::ActionState::Pressed) {
                    mode_dragger = scale_dragger.get();
                }
                if (actions.state("mode.universal", window) ==
                    loom::input::ActionState::Pressed) {
                    mode_dragger = free_dragger.get();
                }
                if (actions.state("mode.uniform_scale", window) ==
                    loom::input::ActionState::Pressed) {
                    mode_dragger = uniform_scale_dragger.get();
                }
                drag_dragger = mode_dragger;
            }

            const loom::MouseState& mouse = window.mouseState();
            const glm::dvec2 screen(mouse.x, mouse.y);
            const glm::dvec2 viewport(window.width(), window.height());
            const auto ray = loom::manipulator::rayFromScreen(
                camera, screen, viewport);
            loom::manipulator::PointerInfo pointer;
            pointer.ray = ray;
            pointer.screen = screen;
            pointer.viewport = viewport;
            pointer.handle_size = handle_size;
            if (dragging) {
                const bool held =
                    drag_with_right ? mouse.right.down : mouse.left.down;
                if (held) {
                    pointer.stage = loom::manipulator::PointerStage::Move;
                    drag_dragger->handle(pointer, subject_transform);
                } else {
                    pointer.stage = loom::manipulator::PointerStage::Finish;
                    drag_dragger->handle(pointer, subject_transform);
                    drag_dragger = mode_dragger;
                    dragging = false;
                    drag_with_right = false;
                }
            } else if (mouse.left.pressed) {
                pointer.stage = loom::manipulator::PointerStage::Start;
                drag_dragger = mode_dragger;
                dragging =
                    drag_dragger->handle(pointer, subject_transform);
                drag_with_right = false;
            } else if (is_earth && mouse.right.pressed) {
                pointer.stage = loom::manipulator::PointerStage::Start;
                drag_dragger = uniform_scale_dragger.get();
                dragging =
                    drag_dragger->handle(pointer, subject_transform);
                drag_with_right = true;
            }

            const float time = context.frameParams().time_seconds;
            const double delta_time =
                static_cast<double>(time) - last_time;
            last_time = time;
            if (is_earth && !dragging && delta_time > 0.0) {
                subject_transform.rotation = glm::normalize(
                    glm::angleAxis(delta_time * 0.18,
                                   glm::dvec3(0.0, 1.0, 0.0)) *
                    subject_transform.rotation);
            }
            scene.setTransform(subject, subject_transform);
            scene.updateWorldTransforms();

            const float orbit = orbit_amplitude * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera_manipulator.setTarget(glm::dvec3(0.0));
            camera_manipulator.setYawPitch(orbit, camera_pitch);
            camera_manipulator.apply(camera);

            loom::manipulator::GizmoGeometry gizmo_geometry;
            if (mode_dragger == rotate_dragger.get()) {
                gizmo_geometry = loom::manipulator::makeRotateGizmo(
                    handle_size, subject_transform.translation);
            } else if (mode_dragger == scale_dragger.get()) {
                gizmo_geometry = loom::manipulator::makeScaleGizmo(
                    handle_size, subject_transform.translation);
            } else if (mode_dragger == uniform_scale_dragger.get()) {
                gizmo_geometry = loom::manipulator::makeUniformScaleGizmo(
                    handle_size, subject_transform.translation);
            } else {
                gizmo_geometry = loom::manipulator::makeTranslateGizmo(
                    handle_size, subject_transform.translation);
            }
            if (auto updated = gizmo_renderer.update(
                    renderer, camera, gizmo_geometry);
                !updated) {
                std::fprintf(stderr, "GizmoRenderer::update failed: %s\n",
                             updated.error().message.c_str());
                return false;
            }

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
