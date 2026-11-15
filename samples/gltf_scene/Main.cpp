#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct NodeDraw {
    int                              node = -1;
    loom::MeshOwner                  mesh;
    std::vector<loom::MaterialOwner> materials;
};

int textureImageIndex(const loom::GltfSceneGraphData& scene,
                      const loom::GltfTextureInfo& info) {
    if (info.texture < 0 ||
        static_cast<size_t>(info.texture) >= scene.textures.size()) {
        return -1;
    }
    const int image = scene.textures[static_cast<size_t>(info.texture)].image;
    if (image < 0 || static_cast<size_t>(image) >= scene.images.size()) {
        return -1;
    }
    return image;
}

loom::SamplerDesc samplerFor(const loom::GltfSceneGraphData& scene,
                             const loom::GltfTextureInfo& info) {
    if (info.texture < 0 ||
        static_cast<size_t>(info.texture) >= scene.textures.size()) {
        return {};
    }
    const int sampler =
        scene.textures[static_cast<size_t>(info.texture)].sampler;
    if (sampler < 0 || static_cast<size_t>(sampler) >= scene.samplers.size()) {
        return {};
    }
    return scene.samplers[static_cast<size_t>(sampler)];
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/model/dragon.glb";
    CLI::App app{"Loom gltf_scene sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--model", model_path, "glTF / GLB model path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: glTF Scene",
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

    auto imported_result = loom::importGltfSceneGraph(model_path);
    if (!imported_result) {
        std::fprintf(stderr, "importGltfSceneGraph failed: %s\n",
                     imported_result.error().message.c_str());
        return 1;
    }
    auto imported = std::move(*imported_result);

    const std::array<std::byte, 4> white_pixels = {
        std::byte{255}, std::byte{255}, std::byte{255}, std::byte{255}};
    auto white_result = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(white_pixels));
    if (!white_result) {
        std::fprintf(stderr, "createTexture (fallback) failed: %s\n",
                     white_result.error().message.c_str());
        return 1;
    }
    loom::TextureOwner white = std::move(*white_result);

    std::vector<loom::TextureOwner> image_textures(
        imported.images.size());
    const auto texture_for = [&](int image_index) -> loom::TextureHandle {
        if (image_index < 0 ||
            static_cast<size_t>(image_index) >= imported.images.size()) {
            return white.view();
        }
        loom::TextureOwner& texture =
            image_textures[static_cast<size_t>(image_index)];
        if (!texture) {
            const loom::GltfImage& image =
                imported.images[static_cast<size_t>(image_index)];
            auto created = renderer.createTexture(
                loom::TextureDesc{
                    .format = loom::TextureFormat::RGBA8_SRGB,
                    .width = image.width,
                    .height = image.height},
                image.pixels);
            if (!created) {
                return white.view();
            }
            texture = std::move(*created);
        }
        return texture.view();
    };

    const auto create_material =
        [&](const loom::GltfMaterial& source) {
        const bool use_spec_gloss =
            source.base_color_texture.texture < 0 &&
            source.diffuse_texture.texture >= 0;
        const loom::GltfTextureInfo albedo_info =
            use_spec_gloss ? source.diffuse_texture
                           : source.base_color_texture;
        const glm::vec4 factor =
            use_spec_gloss ? source.diffuse_factor
                           : source.base_color_factor;
        const auto sampler = samplerFor(imported, albedo_info);

        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_GLTF_SCENE_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_GLTF_SCENE_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .image_views = {{0, 1, sampler}},
            .requires_depth = true,
            .cull_mode = source.double_sided ? loom::CullMode::None
                                             : loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const int image_index = textureImageIndex(imported, albedo_info);
        (void)material->get()->setTexture(0, texture_for(image_index));
        const std::span<const glm::vec4> factor_span(&factor, 1);
        (void)material->get()->setUniform(3,
                                          std::as_bytes(factor_span));
        return std::move(*material);
    };

    std::vector<NodeDraw> node_draws;
    node_draws.reserve(imported.nodes.size());
    for (size_t node_index = 0; node_index < imported.nodes.size();
         ++node_index) {
        const loom::GltfNode& node = imported.nodes[node_index];
        if (node.mesh < 0 ||
            static_cast<size_t>(node.mesh) >= imported.meshes.size()) {
            continue;
        }
        const loom::GltfNodeMesh& node_mesh =
            imported.meshes[static_cast<size_t>(node.mesh)];
        auto mesh = renderer.createMesh(loom::MeshData{node_mesh.mesh});
        if (!mesh) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh.error().message.c_str());
            return 1;
        }
        NodeDraw draw;
        draw.node = static_cast<int>(node_index);
        draw.mesh = std::move(*mesh);
        draw.materials.reserve(node_mesh.primitives.size());
        for (const loom::GltfPrimitive& primitive :
             node_mesh.primitives) {
            if (primitive.material >= 0 &&
                static_cast<size_t>(primitive.material) <
                    imported.materials.size()) {
                draw.materials.push_back(create_material(
                    imported.materials[static_cast<size_t>(
                        primitive.material)]));
            } else {
                draw.materials.push_back(
                    create_material(loom::GltfMaterial{}));
            }
            if (!draw.materials.back()) {
                return 1;
            }
        }
        node_draws.push_back(std::move(draw));
    }

    std::vector<glm::mat4> world_transforms(imported.nodes.size(),
                                            glm::mat4(1.0f));
    std::vector<bool> resolved(imported.nodes.size(), false);
    const auto resolve_world = [&](auto&& self, int index) -> glm::mat4 {
        if (index < 0 ||
            static_cast<size_t>(index) >= imported.nodes.size()) {
            return glm::mat4(1.0f);
        }
        if (resolved[static_cast<size_t>(index)]) {
            return world_transforms[static_cast<size_t>(index)];
        }
        const loom::GltfNode& node =
            imported.nodes[static_cast<size_t>(index)];
        glm::mat4 world = node.local_transform;
        if (node.parent >= 0) {
            world = self(self, node.parent) * world;
        }
        world_transforms[static_cast<size_t>(index)] = world;
        resolved[static_cast<size_t>(index)] = true;
        return world;
    };
    for (size_t i = 0; i < imported.nodes.size(); ++i) {
        (void)resolve_world(resolve_world, static_cast<int>(i));
    }

    glm::vec3 bounds_min(std::numeric_limits<float>::infinity());
    glm::vec3 bounds_max(-std::numeric_limits<float>::infinity());
    for (const NodeDraw& draw : node_draws) {
        const loom::GltfNode& node =
            imported.nodes[static_cast<size_t>(draw.node)];
        if (node.mesh < 0) {
            continue;
        }
        const loom::GltfNodeMesh& node_mesh =
            imported.meshes[static_cast<size_t>(node.mesh)];
        const loom::BoundingBox box = loom::transformBounds(
            node_mesh.mesh.local_bounds,
            world_transforms[static_cast<size_t>(draw.node)]);
        bounds_min = glm::min(bounds_min, box.min);
        bounds_max = glm::max(bounds_max, box.max);
    }
    if (!(bounds_min.x <= bounds_max.x)) {
        bounds_min = glm::vec3(-1.0f);
        bounds_max = glm::vec3(1.0f);
    }
    const glm::vec3 center = (bounds_min + bounds_max) * 0.5f;
    const float radius =
        std::max(glm::length(bounds_max - bounds_min) * 0.5f, 0.5f);
    const float distance = radius * 2.4f;

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(),
        std::max(radius * 0.02f, 0.01f), radius * 20.0f + 10.0f);
    camera.lookAt(center + glm::vec3(0.0f, radius * 0.35f, distance), center,
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "glTF Scene",
            "Test: node hierarchy animates per-node local transforms",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                for (const NodeDraw& draw : node_draws) {
                    const loom::Mesh& mesh = *draw.mesh.get();
                    command_buffer.bindVertexBuffer(
                        0, mesh.vertexBuffer());
                    command_buffer.bindIndexBuffer(mesh.indexBuffer());
                    const loom::GltfNode& node =
                        imported.nodes[static_cast<size_t>(draw.node)];
                    const loom::GltfNodeMesh& node_mesh =
                        imported.meshes[static_cast<size_t>(node.mesh)];
                    for (size_t i = 0; i < node_mesh.primitives.size(); ++i) {
                        command_buffer.bindMaterial(
                            draw.materials[i].view(), mesh.vertexLayout());
                        command_buffer.drawIndexed(
                            node_mesh.primitives[i].index_count, 1,
                            node_mesh.primitives[i].first_index);
                    }
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            std::fill(resolved.begin(), resolved.end(), false);
            for (size_t i = 0; i < imported.nodes.size(); ++i) {
                const loom::GltfNode& node = imported.nodes[i];
                glm::mat4 local = node.local_transform;
                if (node.mesh < 0 && !node.children.empty() &&
                    node.parent >= 0) {
                    local = local * glm::rotate(
                        glm::mat4(1.0f), time * 0.35f,
                        glm::vec3(0.0f, 1.0f, 0.0f));
                }
                if (node.parent >= 0) {
                    world_transforms[i] =
                        world_transforms[static_cast<size_t>(node.parent)] *
                        local;
                } else {
                    world_transforms[i] = local;
                }
                resolved[i] = true;
            }
            for (size_t i = 0; i < imported.nodes.size(); ++i) {
                if (!resolved[i]) {
                    (void)resolve_world(resolve_world, static_cast<int>(i));
                }
            }

            const float orbit = 0.18f * std::sin(time * 0.16f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(),
                std::max(radius * 0.02f, 0.01f), radius * 20.0f + 10.0f);
            camera.lookAt(
                center + glm::vec3(std::sin(orbit) * distance,
                                   radius * 0.35f,
                                   std::cos(orbit) * distance),
                center, glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            for (const NodeDraw& draw : node_draws) {
                const std::span<const glm::mat4> world_span(
                    &world_transforms[static_cast<size_t>(draw.node)], 1);
                for (const loom::MaterialOwner& material : draw.materials) {
                    (void)material.get()->setUniform(
                        1, std::as_bytes(world_span));
                    (void)material.get()->setUniform(
                        2, std::as_bytes(vp_span));
                }
            }

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
