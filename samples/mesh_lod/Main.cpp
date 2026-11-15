#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/builtin/Meshes.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct LodLevel {
    loom::MeshOwner mesh;
};

struct LodObject {
    glm::vec3           position;
    float               scale;
    size_t              selected = 0;
    loom::MaterialOwner material;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-003.png";
    CLI::App app{"Loom mesh_lod sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Sphere texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Mesh LOD",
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
    camera.lookAt(glm::vec3(0.0f, 4.5f, 14.0f), glm::vec3(0.0f, 0.5f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    const std::array<glm::vec4, 3> lod_colors = {
        glm::vec4(0.30f, 0.82f, 0.38f, 1.0f),
        glm::vec4(0.95f, 0.62f, 0.20f, 1.0f),
        glm::vec4(0.92f, 0.26f, 0.22f, 1.0f),
    };
    const std::array<std::array<uint32_t, 2>, 3> lod_resolution = {{
        {48, 24}, {24, 12}, {12, 6}}};

    const auto create_lod_material = [&](glm::vec4 color, float uv_scale) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_LOD_SHADER_DIR) + "/lod.vert.spv",
            .fragment_shader =
                std::string(LOOM_LOD_SHADER_DIR) + "/lod.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, albedo_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const glm::vec4 uv_scale_value(uv_scale, 0.0f, 0.0f, 0.0f);
        const std::span<const glm::vec4> tint(&color, 1);
        const std::span<const glm::vec4> uv_span(&uv_scale_value, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint));
        (void)material->get()->setUniform(4, std::as_bytes(uv_span));
        (void)material->get()->setTexture(0, albedo_texture->view());
        return std::move(*material);
    };

    std::array<LodLevel, 3> levels;
    for (size_t i = 0; i < levels.size(); ++i) {
        loom::builtin::meshes::PrimitiveOptions sphere;
        sphere.type = loom::builtin::meshes::PrimitiveType::Sphere;
        sphere.radius = 0.75f;
        sphere.segments = lod_resolution[i][0];
        sphere.rings = lod_resolution[i][1];
        auto mesh = renderer.createMesh(
            loom::builtin::meshes::makePrimitive(sphere));
        if (!mesh) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh.error().message.c_str());
            return 1;
        }
        levels[i].mesh = std::move(*mesh);
    }

    loom::builtin::meshes::PrimitiveOptions ground;
    ground.type = loom::builtin::meshes::PrimitiveType::Plane;
    ground.width = 24.0f;
    ground.depth = 24.0f;
    auto ground_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(ground));
    if (!ground_result) {
        std::fprintf(stderr, "createMesh (ground) failed: %s\n",
                     ground_result.error().message.c_str());
        return 1;
    }
    auto ground_mesh = std::move(*ground_result);
    loom::MaterialOwner ground_material =
        create_lod_material(glm::vec4(0.35f, 0.40f, 0.36f, 1.0f), 10.0f);
    if (!ground_material) {
        return 1;
    }

    std::vector<LodObject> objects;
    for (int z = -2; z <= 2; ++z) {
        for (int x = -2; x <= 2; ++x) {
            LodObject object;
            object.position = glm::vec3(
                static_cast<float>(x) * 4.5f, 0.75f,
                static_cast<float>(z) * 4.5f);
            object.scale =
                1.0f + 0.12f * static_cast<float>((x + z + 4) % 3);
            object.material = create_lod_material(lod_colors[0], 1.0f);
            if (!object.material) {
                return 1;
            }
            objects.push_back(std::move(object));
        }
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Mesh LOD",
            "Test: green=high, orange=mid, red=low by camera distance",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("lod", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const auto draw = [&](const loom::Mesh& mesh,
                                      loom::MaterialHandle mat) {
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    command_buffer.bindMaterial(mat, mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        static_cast<uint32_t>(mesh.indexCount()));
                };

                draw(*ground_mesh.get(), ground_material.view());
                for (const LodObject& object : objects) {
                    draw(*levels[object.selected].mesh.get(),
                         object.material.view());
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.22f * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 14.0f, 4.5f,
                          std::cos(orbit) * 14.0f),
                glm::vec3(0.0f, 0.5f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            const glm::mat4 ground_world = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -0.02f, 0.0f));
            const std::span<const glm::mat4> ground_world_span(
                &ground_world, 1);
            (void)ground_material.get()->setUniform(
                1, std::as_bytes(ground_world_span));
            (void)ground_material.get()->setUniform(
                2, std::as_bytes(vp_span));

            for (LodObject& object : objects) {
                const float distance =
                    glm::length(camera.position() - object.position);
                if (distance >= 22.0f) {
                    object.selected = 2;
                } else if (distance >= 12.0f) {
                    object.selected = 1;
                } else {
                    object.selected = 0;
                }
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), object.position);
                world = glm::scale(world, glm::vec3(object.scale));
                const std::span<const glm::mat4> world_span(&world, 1);
                const std::span<const glm::vec4> tint_span(
                    &lod_colors[object.selected], 1);
                (void)object.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)object.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
                (void)object.material.get()->setUniform(
                    3, std::as_bytes(tint_span));
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
