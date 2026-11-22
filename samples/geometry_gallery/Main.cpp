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

namespace {

struct GalleryItem {
    loom::MeshOwner     mesh;
    loom::MaterialOwner material;
    glm::vec3           position;
    glm::vec3           scale{1.0f};
    glm::mat4           base_rotation{1.0f};
    float               spin = 0.0f;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-003.png";
    std::string ground_texture_path =
        std::string(LOOM_DATA_DIR) + "/images/forest.png";
    CLI::App app{"Loom geometry_gallery sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Primitive texture path");
    app.add_option("--ground-texture", ground_texture_path,
                   "Ground texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Geometry Gallery",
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
    auto texture = renderer.createTexture(texture_result->desc,
                                          texture_result->pixels);
    if (!texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture.error().message.c_str());
        return 1;
    }
    auto ground_texture_result =
        loom::importTexture(ground_texture_path);
    if (!ground_texture_result) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     ground_texture_result.error().message.c_str());
        return 1;
    }
    auto ground_texture = renderer.createTexture(
        ground_texture_result->desc, ground_texture_result->pixels);
    if (!ground_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     ground_texture.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 3.5f, 12.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Linear;
    sampler.mag_filter = loom::FilterMode::Linear;
    sampler.mipmap_mode = loom::MipmapMode::Linear;
    sampler.address_u = loom::AddressMode::Repeat;
    sampler.address_v = loom::AddressMode::Repeat;

    const auto create_material = [&](glm::vec4 tint, float uv_scale,
                                     loom::TextureHandle albedo) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_GALLERY_SHADER_DIR) + "/geometry.vert.spv",
            .fragment_shader =
                std::string(LOOM_GALLERY_SHADER_DIR) + "/geometry.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const glm::vec4 uv_scale_value(uv_scale, 0.0f, 0.0f, 0.0f);
        const std::span<const glm::vec4> tint_span(&tint, 1);
        const std::span<const glm::vec4> uv_span(&uv_scale_value, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint_span));
        (void)material->get()->setUniform(4, std::as_bytes(uv_span));
        (void)material->get()->setTexture(0, albedo);
        return std::move(*material);
    };

    loom::MaterialOwner ground_material =
        create_material(glm::vec4(0.30f, 0.48f, 0.28f, 1.0f), 12.0f,
                              ground_texture->view());
    if (!ground_material) {
        return 1;
    }
    auto ground_mesh_result = renderer.createMesh(std::move(
        *loom::geometry::makePlane(loom::geometry::PlaneOptions{
            .width = 24.0f,
            .depth = 24.0f,
            .segments_x = 4,
            .segments_z = 4})));
    if (!ground_mesh_result) {
        std::fprintf(stderr, "createMesh (ground) failed: %s\n",
                     ground_mesh_result.error().message.c_str());
        return 1;
    }
    auto ground_mesh = std::move(*ground_mesh_result);

    const std::array<glm::vec4, 6> tints = {
        glm::vec4(1.0f, 0.82f, 0.68f, 1.0f),
        glm::vec4(0.72f, 0.88f, 1.0f, 1.0f),
        glm::vec4(1.0f, 0.70f, 0.82f, 1.0f),
        glm::vec4(0.78f, 1.0f, 0.76f, 1.0f),
        glm::vec4(1.0f, 0.92f, 0.62f, 1.0f),
        glm::vec4(0.84f, 0.74f, 1.0f, 1.0f),
    };

    std::vector<GalleryItem> items;
    const auto add_item = [&](loom::MeshData mesh, glm::vec3 position,
                              glm::vec3 scale, glm::mat4 rotation,
                              float spin, size_t color_index) {
        auto mesh_owner = renderer.createMesh(std::move(mesh));
        if (!mesh_owner) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh_owner.error().message.c_str());
            return false;
        }
        GalleryItem item;
        item.mesh = std::move(*mesh_owner);
        item.material = create_material(tints[color_index], 1.0f,
                                            texture->view());
        item.position = position;
        item.scale = scale;
        item.base_rotation = rotation;
        item.spin = spin;
        if (!item.material) {
            return false;
        }
        items.push_back(std::move(item));
        return true;
    };

    using loom::geometry::PrimitiveSpec;

    const auto add_primitive =
        [&](const PrimitiveSpec& spec, glm::vec3 position, glm::vec3 scale,
            glm::mat4 rotation, float spin, size_t color_index) {
            auto mesh = loom::geometry::makePrimitive(spec);
            if (!mesh) {
                std::fprintf(stderr, "makePrimitive failed: %s\n",
                             mesh.error().message.c_str());
                return false;
            }
            return add_item(std::move(*mesh), position, std::move(scale),
                            std::move(rotation), spin, color_index);
        };

    if (!add_primitive(
            PrimitiveSpec{loom::geometry::PlaneOptions{
                .width = 1.6f, .depth = 1.6f}},
            glm::vec3(-4.0f, 1.0f, 0.0f), glm::vec3(1.0f),
            glm::rotate(glm::mat4(1.0f), 1.5707963f,
                        glm::vec3(1.0f, 0.0f, 0.0f)),
            0.35f, 0)) {
        return 1;
    }

    if (!add_primitive(
            PrimitiveSpec{loom::geometry::CubeOptions{}},
            glm::vec3(-2.4f, 1.0f, 0.0f), glm::vec3(1.5f),
            glm::mat4(1.0f), -0.30f, 1)) {
        return 1;
    }

    if (!add_primitive(
            PrimitiveSpec{loom::geometry::CircleOptions{
                .radius = 0.9f, .segments = 48}},
            glm::vec3(-0.8f, 1.2f, 0.0f), glm::vec3(1.0f),
            glm::rotate(glm::mat4(1.0f), 1.5707963f,
                        glm::vec3(1.0f, 0.0f, 0.0f)),
            0.28f, 2)) {
        return 1;
    }

    if (!add_primitive(
            PrimitiveSpec{loom::geometry::SphereOptions{
                .radius = 0.9f, .segments = 40, .rings = 20}},
            glm::vec3(0.8f, 1.0f, 0.0f), glm::vec3(1.0f),
            glm::mat4(1.0f), 0.32f, 3)) {
        return 1;
    }

    if (!add_primitive(
            PrimitiveSpec{loom::geometry::CylinderOptions{
                .radius = 0.7f, .height = 1.7f, .segments = 40}},
            glm::vec3(2.4f, 0.95f, 0.0f), glm::vec3(1.0f),
            glm::mat4(1.0f), -0.26f, 4)) {
        return 1;
    }

    if (!add_primitive(
            PrimitiveSpec{loom::geometry::ConeOptions{
                .radius = 0.8f, .height = 1.8f, .segments = 40}},
            glm::vec3(4.0f, 1.0f, 0.0f), glm::vec3(1.0f),
            glm::mat4(1.0f), 0.30f, 5)) {
        return 1;
    }

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Geometry Gallery",
            "Test: unified makePrimitive + textures on quad/cube/circle/"
            "sphere/cylinder/cone",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("gallery", [&](loom::PassBuilder& builder) {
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
                for (const GalleryItem& item : items) {
                    draw(*item.mesh.get(), item.material.view());
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.16f * std::sin(time * 0.18f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 12.0f, 3.5f,
                          std::cos(orbit) * 12.0f),
                glm::vec3(0.0f, 1.0f, 0.0f),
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

            for (GalleryItem& item : items) {
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), item.position);
                world = glm::rotate(world, time * item.spin,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                world = world * item.base_rotation;
                world = glm::scale(world, item.scale);
                const std::span<const glm::mat4> world_span(&world, 1);
                (void)item.material.get()->setUniform(
                    1, std::as_bytes(world_span));
                (void)item.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
