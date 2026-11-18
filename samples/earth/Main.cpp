#include <loom/Loom.h>
#include <loom_ext/manipulator/Manipulator.h>
#include <loom_ext/scene/Scene.h>
#include <loom_ext/world/Terrain.h>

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

namespace {

constexpr uint32_t kTextureWidth = 1024;
constexpr uint32_t kTextureHeight = 512;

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

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom earth sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Earth",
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

    loom::TextureOwner texture = createEarthTexture(renderer);
    if (!texture) {
        std::fprintf(stderr, "createTexture failed\n");
        return 1;
    }

    loom::world::CubeSphereDesc sphere_desc;
    sphere_desc.segments = 48;
    sphere_desc.radius = 1.5;
    auto mesh_result = renderer.createMesh(
        loom::world::buildCubeSphere(sphere_desc));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Linear;
    sampler.mag_filter = loom::FilterMode::Linear;
    sampler.address_u = loom::AddressMode::Repeat;
    sampler.address_v = loom::AddressMode::ClampToEdge;
    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_EARTH_SHADER_DIR) + "/earth.vert.spv",
        .fragment_shader =
            std::string(LOOM_EARTH_SHADER_DIR) + "/earth.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0, 1, sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setTexture(0, texture.view());

    loom::scene::Scene scene;
    const auto earth = scene.create();
    loom::scene::MeshRenderer renderer_component;
    renderer_component.mesh = mesh.view();
    renderer_component.material = material.view();
    renderer_component.local_bounds = mesh.get()->localBounds();
    scene.setMeshRenderer(earth, renderer_component);

    loom::scene::Transform earth_transform;
    earth_transform.rotation = glm::angleAxis(
        0.35, glm::dvec3(1.0, 0.0, 0.0));
    scene.setTransform(earth, earth_transform);
    scene.updateWorldTransforms();

    loom::manipulator::Manipulator manipulator;
    loom::scene::Transform drag_start = earth_transform;
    loom::manipulator::Kind drag_kind = loom::manipulator::Kind::Rotate;
    bool dragging = false;
    double last_time = 0.0;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 6.5f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Earth",
            "Test: cube-sphere globe; drag to rotate, right-drag to scale",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("earth", [&](loom::PassBuilder& builder) {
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
                    const loom::Mesh* draw_mesh = item.mesh.get();
                    if (draw_mesh == nullptr || !item.material) {
                        continue;
                    }
                    command_buffer.bindVertexBuffer(
                        0, draw_mesh->vertexBuffer());
                    command_buffer.bindIndexBuffer(
                        draw_mesh->indexBuffer());
                    command_buffer.bindMaterial(
                        item.material, draw_mesh->vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(draw_mesh->indexCount()));
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const double delta_time =
                static_cast<double>(time) - last_time;
            last_time = time;

            const loom::MouseState& mouse = window.mouseState();
            const glm::dvec2 screen(mouse.x, mouse.y);
            const glm::dvec2 viewport(window.width(), window.height());
            const auto ray = loom::manipulator::rayFromScreen(
                camera, screen, viewport);
            if (dragging) {
                const bool held =
                    (drag_kind == loom::manipulator::Kind::Rotate &&
                     mouse.left.down) ||
                    (drag_kind == loom::manipulator::Kind::UniformScale &&
                     mouse.right.down);
                if (held) {
                    const auto delta = manipulator.update(ray);
                    loom::scene::Transform updated = drag_start;
                    loom::manipulator::applyDelta(updated, delta);
                    earth_transform = updated;
                } else {
                    manipulator.end();
                    dragging = false;
                }
            } else if (mouse.left.pressed) {
                drag_kind = loom::manipulator::Kind::Rotate;
                manipulator.setKind(drag_kind);
                drag_start = earth_transform;
                dragging = manipulator.begin(ray, drag_start, 3.0);
            } else if (mouse.right.pressed) {
                drag_kind = loom::manipulator::Kind::UniformScale;
                manipulator.setKind(drag_kind);
                drag_start = earth_transform;
                dragging = manipulator.begin(ray, drag_start, 3.0);
            }

            if (!dragging && delta_time > 0.0) {
                earth_transform.rotation = glm::normalize(
                    glm::angleAxis(delta_time * 0.18,
                                   glm::dvec3(0.0, 1.0, 0.0)) *
                    earth_transform.rotation);
            }
            scene.setTransform(earth, earth_transform);
            scene.updateWorldTransforms();

            const float orbit = 0.12f * std::sin(time * 0.15f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 6.5f, 0.0f,
                          std::cos(orbit) * 6.5f),
                glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 vp = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&vp, 1);
            std::vector<loom::RenderItem> items;
            scene.extractRenderItems(items, glm::dvec3(0.0));
            for (const loom::RenderItem& item : items) {
                if (item.material) {
                    const std::span<const glm::mat4> world_span(
                        &item.world_transform, 1);
                    (void)item.material.get()->setUniform(
                        1, std::as_bytes(world_span));
                    (void)item.material.get()->setUniform(
                        2, std::as_bytes(vp_span));
                }
            }
            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
