#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/builtin/Meshes.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr float kPi = 3.14159265359f;

loom::MeshData makeSphere(uint32_t stacks, uint32_t slices,
                          float radius) {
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

struct MaterialSpec {
    glm::vec3 base_color;
    float     metallic;
    float     roughness;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom ibl_pbr sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: IBL PBR",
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

    const char* const face_names[6] = {
        "posx.jpg", "negx.jpg", "posy.jpg",
        "negy.jpg", "posz.jpg", "negz.jpg",
    };
    loom::TextureImage environment_image;
    for (int face = 0; face < 6; ++face) {
        auto imported = loom::importTexture(
            std::string(LOOM_DATA_DIR) + "/images/skansen/" +
            face_names[face]);
        if (!imported) {
            std::fprintf(stderr, "importTexture failed: %s\n",
                         imported.error().message.c_str());
            return 1;
        }
        if (face == 0) {
            environment_image.desc = imported->desc;
            environment_image.desc.array_layers = 6;
            environment_image.desc.mip_levels = 6;
        } else if (imported->desc.width != environment_image.desc.width ||
                   imported->desc.height != environment_image.desc.height ||
                   imported->desc.format != environment_image.desc.format) {
            std::fprintf(stderr, "cubemap faces have mismatched formats\n");
            return 1;
        }
        environment_image.pixels.insert(environment_image.pixels.end(),
                                        imported->pixels.begin(),
                                        imported->pixels.end());
    }

    auto environment_result = renderer.createTexture(
        environment_image.desc,
        std::span<const std::byte>(environment_image.pixels));
    if (!environment_result) {
        std::fprintf(stderr, "createTexture (environment) failed: %s\n",
                     environment_result.error().message.c_str());
        return 1;
    }
    auto environment = std::move(*environment_result);

    loom::SamplerDesc environment_sampler;
    environment_sampler.min_filter = loom::FilterMode::Linear;
    environment_sampler.mag_filter = loom::FilterMode::Linear;
    environment_sampler.mipmap_mode = loom::MipmapMode::Linear;
    environment_sampler.address_u = loom::AddressMode::ClampToEdge;
    environment_sampler.address_v = loom::AddressMode::ClampToEdge;
    environment_sampler.max_lod =
        static_cast<float>(environment_image.desc.mip_levels - 1);

    auto sphere_result = renderer.createMesh(makeSphere(32, 64, 0.9f));
    if (!sphere_result) {
        std::fprintf(stderr, "createMesh (sphere) failed: %s\n",
                     sphere_result.error().message.c_str());
        return 1;
    }
    auto sphere = std::move(*sphere_result);

    auto cube_result = renderer.createMesh(loom::builtin::meshes::cube());
    if (!cube_result) {
        std::fprintf(stderr, "createMesh (cube) failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    auto background_mesh_result =
        renderer.createMesh(loom::builtin::meshes::triangle());
    if (!background_mesh_result) {
        std::fprintf(stderr, "createMesh (background) failed: %s\n",
                     background_mesh_result.error().message.c_str());
        return 1;
    }
    auto background_mesh = std::move(*background_mesh_result);

    const auto create_material = [&](const MaterialSpec& spec) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_IBL_SHADER_DIR) + "/pbr.vert.spv",
            .fragment_shader =
                std::string(LOOM_IBL_SHADER_DIR) + "/pbr.frag.spv",
            .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                                {4, static_cast<uint32_t>(sizeof(glm::vec4))},
                                {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, environment_sampler}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const glm::vec4 base_metallic(spec.base_color, spec.metallic);
        const glm::vec4 roughness(spec.roughness, 0.0f, 0.0f, 0.0f);
        const std::span<const glm::vec4> base_span(&base_metallic, 1);
        const std::span<const glm::vec4> rough_span(&roughness, 1);
        (void)created->get()->setUniform(3, std::as_bytes(base_span));
        (void)created->get()->setUniform(4, std::as_bytes(rough_span));
        (void)created->get()->setTexture(0, environment.view());
        return std::move(*created);
    };

    auto background_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_IBL_SHADER_DIR) + "/environment.vert.spv",
            .fragment_shader =
                std::string(LOOM_IBL_SHADER_DIR) + "/environment.frag.spv",
            .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .image_views = {{0, 1, environment_sampler}},
            .depth_test = false,
            .depth_write = false,
            .cull_mode = loom::CullMode::None,
        });
    if (!background_material_result) {
        std::fprintf(stderr, "createMaterial (background) failed: %s\n",
                     background_material_result.error().message.c_str());
        return 1;
    }
    auto background_material = std::move(*background_material_result);
    (void)background_material.get()->setTexture(0, environment.view());

    struct SphereItem {
        glm::vec3          position;
        MaterialSpec       spec;
        loom::MaterialOwner material;
    };
    std::vector<SphereItem> spheres;
    spheres.reserve(5);
    spheres.push_back(
        SphereItem{{-4.0f, 0.9f, 0.0f}, {{0.9f, 0.22f, 0.18f}, 0.0f, 0.08f}, {}});
    spheres.push_back(
        SphereItem{{-2.0f, 0.9f, 0.0f}, {{0.2f, 0.75f, 0.32f}, 0.0f, 0.35f}, {}});
    spheres.push_back(
        SphereItem{{0.0f, 0.9f, 0.0f}, {{0.18f, 0.42f, 0.95f}, 0.0f, 0.75f}, {}});
    spheres.push_back(
        SphereItem{{2.0f, 0.9f, 0.0f}, {{1.0f, 0.68f, 0.22f}, 1.0f, 0.2f}, {}});
    spheres.push_back(
        SphereItem{{4.0f, 0.9f, 0.0f}, {{0.82f, 0.85f, 0.9f}, 1.0f, 0.55f}, {}});
    for (SphereItem& item : spheres) {
        item.material = create_material(item.spec);
        if (!item.material) {
            return 1;
        }
    }

    auto ground_material = create_material(
        MaterialSpec{{0.16f, 0.17f, 0.2f}, 0.0f, 0.85f});
    if (!ground_material) {
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("environment", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& mesh = *background_mesh.get();
                command_buffer.bindVertexBuffer(0,
                                                mesh.vertexBuffer());
                command_buffer.bindMaterial(background_material.view(),
                                            mesh.vertexLayout());
                command_buffer.draw(3);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.16f * std::sin(time * 0.22f);
            loom::Camera camera;
            camera.setPerspective(
                46.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 8.5f, 2.8f,
                          std::cos(orbit) * 8.5f),
                glm::vec3(0.0f, 0.8f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const glm::mat4 inverse_view_projection =
                glm::inverse(view_projection);
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::mat4> view_projection_span(
                &view_projection, 1);
            const std::span<const glm::mat4> inverse_span(
                &inverse_view_projection, 1);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            (void)background_material.get()->setUniform(
                1, std::as_bytes(inverse_span));

            const auto update_material = [&](loom::MaterialHandle material) {
                (void)material.get()->setUniform(
                    2, std::as_bytes(view_projection_span));
                (void)material.get()->setUniform(
                    5, std::as_bytes(camera_span));
            };

            update_material(ground_material.view());
            for (SphereItem& item : spheres) {
                update_material(item.material.view());
            }

            glm::mat4 ground =
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.05f, 0.0f));
            ground = glm::scale(ground, glm::vec3(20.0f, 0.1f, 20.0f));
            renderer.draw(cube, ground_material, ground);

            for (const SphereItem& item : spheres) {
                const glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), item.position);
                renderer.draw(sphere, item.material, world);
            }
            return true;
        });
}
