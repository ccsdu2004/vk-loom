#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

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

#ifndef LOOM_DATA_DIR
#define LOOM_DATA_DIR "data"
#endif

#ifndef LOOM_TEXT_SHADER_DIR
#define LOOM_TEXT_SHADER_DIR "shaders"
#endif

#ifndef LOOM_GLTF_VIEWER_SHADER_DIR
#define LOOM_GLTF_VIEWER_SHADER_DIR "shaders"
#endif

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

namespace {

enum class Mode {
    Basic,
    Materials,
    Scene,
};

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "basic") {
        mode = Mode::Basic;
        return true;
    }
    if (value == "materials") {
        mode = Mode::Materials;
        return true;
    }
    if (value == "scene") {
        mode = Mode::Scene;
        return true;
    }
    return false;
}

struct ModelPushConstants {
    glm::vec4 light_position{3.0f, 4.0f, 2.0f, 1.0f};
    glm::vec4 light_color{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec4 camera_position{0.0f, 0.0f, 3.0f, 1.0f};
    glm::vec4 base_color{0.55f, 0.72f, 0.85f, 1.0f};
};

template <typename Scene>
int textureImageIndex(const Scene& scene,
                      const loom::GltfTextureInfo& info) {
    if (info.texture < 0 ||
        static_cast<size_t>(info.texture) >= scene.textures.size()) {
        return -1;
    }
    const int image = scene.textures[static_cast<size_t>(info.texture)].image;
    if (image < 0 || static_cast<size_t>(image) >= scene.images.size() ||
        scene.images[static_cast<size_t>(image)].pixels.empty()) {
        return -1;
    }
    return image;
}

template <typename Scene>
loom::SamplerDesc samplerFor(const Scene& scene,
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

loom::Expected<loom::TextureOwner, loom::Error> createImageTexture(
    loom::Renderer& renderer, const loom::GltfImage& image,
    loom::TextureFormat format) {
    loom::TextureDesc desc;
    desc.format = format;
    desc.width = image.width;
    desc.height = image.height;
    desc.mip_levels = 1;
    desc.array_layers = 1;
    return renderer.createTexture(desc, image.pixels);
}

loom::Expected<loom::TextureOwner, loom::Error> createSolidTexture(
    loom::Renderer& renderer, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
    loom::TextureFormat format) {
    const std::array<std::byte, 4> pixels = {
        static_cast<std::byte>(r), static_cast<std::byte>(g),
        static_cast<std::byte>(b), static_cast<std::byte>(a)};
    loom::TextureDesc desc;
    desc.format = format;
    desc.width = 1;
    desc.height = 1;
    desc.mip_levels = 1;
    desc.array_layers = 1;
    return renderer.createTexture(desc, std::span<const std::byte>(pixels));
}

struct BasicScene {
    loom::MeshOwner     mesh;
    loom::MaterialOwner material;
    glm::vec3           center{0.0f};
    float               scale = 1.0f;
    loom::Camera        camera;
};

bool setupBasic(loom::Renderer& renderer, const std::string& model_path,
                BasicScene& scene) {
    auto imported = loom::importGLTF(model_path);
    if (!imported) {
        std::fprintf(stderr, "importGLTF failed: %s\n",
                     imported.error().message.c_str());
        return false;
    }
    loom::MeshData mesh_data = std::move(*imported);

    const loom::BoundingBox& bounds = mesh_data.local_bounds;
    scene.center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    scene.scale = 1.6f / max_extent;

    auto mesh = renderer.createMesh(std::move(mesh_data));
    if (!mesh) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh.error().message.c_str());
        return false;
    }
    scene.mesh = std::move(*mesh);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_GLTF_VIEWER_SHADER_DIR) + "/model.vert.spv",
        .fragment_shader =
            std::string(LOOM_GLTF_VIEWER_SHADER_DIR) + "/model.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .push_constants = {{0, static_cast<uint32_t>(
                                   sizeof(ModelPushConstants))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material.error().message.c_str());
        return false;
    }
    scene.material = std::move(*material);
    return true;
}

void updateBasic(BasicScene& scene, float aspect, float time) {
    scene.camera.setPerspective(50.0f, aspect, 0.1f, 100.0f);
    scene.camera.lookAt(glm::vec3(0.0f, 0.2f, 3.2f), glm::vec3(0.0f),
                        glm::vec3(0.0f, 1.0f, 0.0f));

    ModelPushConstants push_constants;
    push_constants.camera_position = glm::vec4(scene.camera.position(), 1.0f);
    const std::span<const ModelPushConstants> push_span(&push_constants, 1);
    (void)scene.material.get()->setPushConstants(std::as_bytes(push_span));

    const glm::mat4 view_projection = scene.camera.viewProjection();
    const std::span<const glm::mat4> view_projection_span(
        &view_projection, 1);
    (void)scene.material.get()->setUniform(
        2, std::as_bytes(view_projection_span));

    glm::mat4 world = glm::rotate(glm::mat4(1.0f), time * 0.6f,
                                  glm::vec3(0.0f, 1.0f, 0.0f));
    world = glm::scale(world, glm::vec3(scene.scale));
    world = glm::translate(world, -scene.center);
    const std::span<const glm::mat4> world_span(&world, 1);
    (void)scene.material.get()->setUniform(1, std::as_bytes(world_span));
}

void drawBasic(const BasicScene& scene, loom::CommandBuffer& command_buffer) {
    if (!scene.mesh || !scene.material) {
        return;
    }
    const loom::Mesh& mesh = *scene.mesh.get();
    command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
    command_buffer.bindIndexBuffer(mesh.indexBuffer());
    command_buffer.bindMaterial(scene.material.view(), mesh.vertexLayout());
    command_buffer.drawIndexed(static_cast<uint32_t>(mesh.indexCount()));
}

struct MaterialEntry {
    loom::MaterialOwner             material;
    std::vector<loom::TextureOwner> textures;
};

struct MaterialsScene {
    loom::GltfSceneData           data;
    loom::MeshOwner               mesh;
    std::vector<MaterialEntry>    materials;
    MaterialEntry                 fallback;
    glm::vec3                     center{0.0f};
    float                         radius = 1.0f;
    float                         distance = 2.0f;
    loom::Camera                  camera;
};

bool setupMaterials(loom::Renderer& renderer, const std::string& model_path,
                    loom::TextureHandle white, loom::TextureHandle black,
                    loom::TextureHandle flat_normal, MaterialsScene& scene) {
    auto imported_result = loom::importGltfScene(model_path);
    if (!imported_result) {
        std::fprintf(stderr, "importGltfScene failed: %s\n",
                     imported_result.error().message.c_str());
        return false;
    }
    auto imported = std::move(*imported_result);

    auto mesh = renderer.createMesh(std::move(imported.mesh));
    if (!mesh) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh.error().message.c_str());
        return false;
    }
    scene.mesh = std::move(*mesh);

    const glm::mat4 identity(1.0f);
    const std::span<const glm::mat4> identity_span(&identity, 1);

    const auto create_material =
        [&](const loom::GltfMaterial& source)
        -> loom::Expected<MaterialEntry, loom::Error> {
        MaterialEntry entry;

        const bool use_spec_gloss =
            source.base_color_texture.texture < 0 &&
            source.diffuse_texture.texture >= 0;
        const loom::GltfTextureInfo albedo_info =
            use_spec_gloss ? source.diffuse_texture
                           : source.base_color_texture;
        const glm::vec4 base_factor =
            use_spec_gloss ? source.diffuse_factor
                           : source.base_color_factor;

        const float roughness =
            use_spec_gloss
                ? std::clamp(1.0f - source.glossiness_factor, 0.18f, 1.0f)
                : source.roughness_factor;
        const float metallic =
            use_spec_gloss ? 0.0f : source.metallic_factor;

        loom::MaterialDesc desc;
        desc.vertex_shader =
            std::string(LOOM_GLTF_VIEWER_SHADER_DIR) + "/material.vert.spv";
        desc.fragment_shader =
            std::string(LOOM_GLTF_VIEWER_SHADER_DIR) + "/material.frag.spv";
        desc.uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
            {5, static_cast<uint32_t>(sizeof(glm::vec4))},
            {6, static_cast<uint32_t>(sizeof(glm::vec4))},
        };
        desc.image_views = {
            {0, 1, samplerFor(imported, albedo_info)},
            {7, 1, samplerFor(imported, source.normal_texture)},
            {8, 1, samplerFor(imported, source.occlusion_texture)},
            {9, 1, samplerFor(imported, source.emissive_texture)},
        };
        desc.requires_depth = true;
        desc.cull_mode = source.double_sided ? loom::CullMode::None
                                             : loom::CullMode::Back;
        if (source.alpha_mode == loom::GltfAlphaMode::Blend) {
            desc.blend_mode = loom::BlendMode::AlphaBlend;
            desc.depth_write = false;
        }

        auto material = renderer.createMaterial(std::move(desc));
        if (!material) {
            return material.error();
        }
        entry.material = std::move(*material);

        const auto bind_texture =
            [&](uint32_t binding, const loom::GltfTextureInfo& info,
                loom::TextureFormat format, loom::TextureHandle fallback)
            -> loom::Expected<void, loom::Error> {
            const int image_index = textureImageIndex(imported, info);
            if (image_index < 0) {
                auto bound = entry.material.get()->setTexture(binding, fallback);
                if (!bound) {
                    return bound.error();
                }
                return {};
            }
            auto texture = createImageTexture(
                renderer, imported.images[static_cast<size_t>(image_index)],
                format);
            if (!texture) {
                return texture.error();
            }
            auto bound = entry.material.get()->setTexture(
                binding, texture->view());
            if (!bound) {
                return bound.error();
            }
            entry.textures.push_back(std::move(*texture));
            return {};
        };

        auto albedo = bind_texture(
            0, albedo_info, loom::TextureFormat::RGBA8_SRGB, white);
        auto normal = bind_texture(
            7, source.normal_texture, loom::TextureFormat::RGBA8_UNORM,
            flat_normal);
        auto occlusion = bind_texture(
            8, source.occlusion_texture, loom::TextureFormat::RGBA8_UNORM,
            white);
        auto emissive = bind_texture(
            9, source.emissive_texture, loom::TextureFormat::RGBA8_SRGB,
            black);
        if (!albedo) {
            return albedo.error();
        }
        if (!normal) {
            return normal.error();
        }
        if (!occlusion) {
            return occlusion.error();
        }
        if (!emissive) {
            return emissive.error();
        }

        const glm::vec4 params(
            metallic, roughness, source.normal_texture.scale,
            source.occlusion_texture.scale);
        const float alpha_cutoff =
            source.alpha_mode == loom::GltfAlphaMode::Opaque
                ? 0.0f
                : source.alpha_cutoff;
        const glm::vec4 emissive_factor(
            source.emissive_factor, alpha_cutoff);

        const std::span<const glm::vec4> base_span(&base_factor, 1);
        const std::span<const glm::vec4> params_span(&params, 1);
        const std::span<const glm::vec4> emissive_span(
            &emissive_factor, 1);
        (void)entry.material.get()->setUniform(
            1, std::as_bytes(identity_span));
        (void)entry.material.get()->setUniform(3, std::as_bytes(base_span));
        (void)entry.material.get()->setUniform(4, std::as_bytes(params_span));
        (void)entry.material.get()->setUniform(5,
                                               std::as_bytes(emissive_span));
        return entry;
    };

    scene.materials.reserve(imported.materials.size());
    for (const loom::GltfMaterial& material : imported.materials) {
        auto entry = create_material(material);
        if (!entry) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         entry.error().message.c_str());
            return false;
        }
        scene.materials.push_back(std::move(*entry));
    }

    auto fallback_entry = create_material(loom::GltfMaterial{});
    if (!fallback_entry) {
        std::fprintf(stderr, "fallback material failed: %s\n",
                     fallback_entry.error().message.c_str());
        return false;
    }
    scene.fallback = std::move(*fallback_entry);

    const loom::BoundingBox& bounds = scene.mesh.get()->localBounds();
    scene.center = (bounds.min + bounds.max) * 0.5f;
    scene.radius =
        std::max(glm::length(bounds.max - bounds.min) * 0.5f, 0.5f);
    scene.distance = scene.radius * 2.1f;

    scene.data = std::move(imported);
    return true;
}

void updateMaterials(MaterialsScene& scene, uint32_t width, uint32_t height,
                     float time) {
    const float aspect =
        static_cast<float>(width) / static_cast<float>(height);
    const float orbit = 0.18f * std::sin(time * 0.20f);
    scene.camera.setPerspective(
        45.0f, aspect, std::max(scene.radius * 0.02f, 0.01f),
        scene.radius * 20.0f + 10.0f);
    scene.camera.lookAt(
        scene.center + glm::vec3(std::sin(orbit) * scene.distance,
                                 scene.radius * 0.35f,
                                 std::cos(orbit) * scene.distance),
        scene.center, glm::vec3(0.0f, 1.0f, 0.0f));

    const glm::mat4 view_projection = scene.camera.viewProjection();
    const std::span<const glm::mat4> view_projection_span(
        &view_projection, 1);
    const glm::vec4 camera_position(scene.camera.position(), 1.0f);
    const std::span<const glm::vec4> camera_span(&camera_position, 1);

    for (MaterialEntry& entry : scene.materials) {
        (void)entry.material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        (void)entry.material.get()->setUniform(
            6, std::as_bytes(camera_span));
    }
    (void)scene.fallback.material.get()->setUniform(
        2, std::as_bytes(view_projection_span));
    (void)scene.fallback.material.get()->setUniform(
        6, std::as_bytes(camera_span));
}

void drawMaterials(const MaterialsScene& scene,
                   loom::CommandBuffer& command_buffer) {
    if (!scene.mesh) {
        return;
    }
    const loom::Mesh& mesh = *scene.mesh.get();
    command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
    command_buffer.bindIndexBuffer(mesh.indexBuffer());
    for (const loom::GltfPrimitive& primitive : scene.data.primitives) {
        loom::MaterialHandle material = scene.fallback.material.view();
        if (primitive.material >= 0 &&
            static_cast<size_t>(primitive.material) <
                scene.materials.size()) {
            material =
                scene.materials[static_cast<size_t>(primitive.material)]
                    .material.view();
        }
        command_buffer.bindMaterial(material, mesh.vertexLayout());
        command_buffer.drawIndexed(
            primitive.index_count, 1, primitive.first_index);
    }
}

struct NodeDraw {
    int                              node = -1;
    loom::MeshOwner                  mesh;
    std::vector<loom::MaterialOwner> materials;
};

struct SceneGraphScene {
    loom::GltfSceneGraphData        data;
    std::vector<NodeDraw>           node_draws;
    std::vector<loom::TextureOwner> image_textures;
    std::vector<glm::mat4>          world_transforms;
    std::vector<bool>               resolved;
    glm::vec3                       center{0.0f};
    float                           radius = 1.0f;
    float                           distance = 2.0f;
    loom::Camera                    camera;
};

bool setupSceneGraph(loom::Renderer& renderer, const std::string& model_path,
                     loom::TextureHandle white, SceneGraphScene& scene) {
    auto imported_result = loom::importGltfSceneGraph(model_path);
    if (!imported_result) {
        std::fprintf(stderr, "importGltfSceneGraph failed: %s\n",
                     imported_result.error().message.c_str());
        return false;
    }
    auto imported = std::move(*imported_result);

    scene.image_textures.resize(imported.images.size());
    const auto texture_for = [&](int image_index) -> loom::TextureHandle {
        if (image_index < 0 ||
            static_cast<size_t>(image_index) >= imported.images.size()) {
            return white;
        }
        loom::TextureOwner& texture =
            scene.image_textures[static_cast<size_t>(image_index)];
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
                return white;
            }
            texture = std::move(*created);
        }
        return texture.view();
    };

    const auto create_material =
        [&](const loom::GltfMaterial& source) -> loom::MaterialOwner {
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
                std::string(LOOM_GLTF_VIEWER_SHADER_DIR) +
                "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_GLTF_VIEWER_SHADER_DIR) +
                "/scene.frag.spv",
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

    scene.node_draws.reserve(imported.nodes.size());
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
            return false;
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
                return false;
            }
        }
        scene.node_draws.push_back(std::move(draw));
    }

    scene.world_transforms.assign(imported.nodes.size(), glm::mat4(1.0f));
    scene.resolved.assign(imported.nodes.size(), false);
    const auto resolve_world = [&](auto&& self, int index) -> glm::mat4 {
        if (index < 0 ||
            static_cast<size_t>(index) >= imported.nodes.size()) {
            return glm::mat4(1.0f);
        }
        if (scene.resolved[static_cast<size_t>(index)]) {
            return scene.world_transforms[static_cast<size_t>(index)];
        }
        const loom::GltfNode& node =
            imported.nodes[static_cast<size_t>(index)];
        glm::mat4 world = node.local_transform;
        if (node.parent >= 0) {
            world = self(self, node.parent) * world;
        }
        scene.world_transforms[static_cast<size_t>(index)] = world;
        scene.resolved[static_cast<size_t>(index)] = true;
        return world;
    };
    for (size_t i = 0; i < imported.nodes.size(); ++i) {
        (void)resolve_world(resolve_world, static_cast<int>(i));
    }

    glm::vec3 bounds_min(std::numeric_limits<float>::infinity());
    glm::vec3 bounds_max(-std::numeric_limits<float>::infinity());
    for (const NodeDraw& draw : scene.node_draws) {
        const loom::GltfNode& node =
            imported.nodes[static_cast<size_t>(draw.node)];
        if (node.mesh < 0) {
            continue;
        }
        const loom::GltfNodeMesh& node_mesh =
            imported.meshes[static_cast<size_t>(node.mesh)];
        const loom::BoundingBox box = loom::transformBounds(
            node_mesh.mesh.local_bounds,
            scene.world_transforms[static_cast<size_t>(draw.node)]);
        bounds_min = glm::min(bounds_min, box.min);
        bounds_max = glm::max(bounds_max, box.max);
    }
    if (!(bounds_min.x <= bounds_max.x)) {
        bounds_min = glm::vec3(-1.0f);
        bounds_max = glm::vec3(1.0f);
    }
    scene.center = (bounds_min + bounds_max) * 0.5f;
    scene.radius =
        std::max(glm::length(bounds_max - bounds_min) * 0.5f, 0.5f);
    scene.distance = scene.radius * 2.4f;

    scene.data = std::move(imported);
    return true;
}

void updateSceneGraph(SceneGraphScene& scene, float time, uint32_t width,
                      uint32_t height) {
    loom::GltfSceneGraphData& data = scene.data;

    const auto local_for = [&](const loom::GltfNode& node) {
        glm::mat4 local = node.local_transform;
        if (node.mesh < 0 && !node.children.empty() && node.parent >= 0) {
            local = local * glm::rotate(
                glm::mat4(1.0f), time * 0.35f,
                glm::vec3(0.0f, 1.0f, 0.0f));
        }
        return local;
    };

    const auto resolve_world = [&](auto&& self, int index) -> glm::mat4 {
        if (index < 0 ||
            static_cast<size_t>(index) >= data.nodes.size()) {
            return glm::mat4(1.0f);
        }
        if (scene.resolved[static_cast<size_t>(index)]) {
            return scene.world_transforms[static_cast<size_t>(index)];
        }
        const loom::GltfNode& node =
            data.nodes[static_cast<size_t>(index)];
        glm::mat4 world = local_for(node);
        if (node.parent >= 0) {
            world = self(self, node.parent) * world;
        }
        scene.world_transforms[static_cast<size_t>(index)] = world;
        scene.resolved[static_cast<size_t>(index)] = true;
        return world;
    };

    std::fill(scene.resolved.begin(), scene.resolved.end(), false);
    for (size_t i = 0; i < data.nodes.size(); ++i) {
        (void)resolve_world(resolve_world, static_cast<int>(i));
    }

    const float aspect =
        static_cast<float>(width) / static_cast<float>(height);
    const float orbit = 0.18f * std::sin(time * 0.16f);
    scene.camera.setPerspective(
        45.0f, aspect, std::max(scene.radius * 0.02f, 0.01f),
        scene.radius * 20.0f + 10.0f);
    scene.camera.lookAt(
        scene.center + glm::vec3(std::sin(orbit) * scene.distance,
                                 scene.radius * 0.35f,
                                 std::cos(orbit) * scene.distance),
        scene.center, glm::vec3(0.0f, 1.0f, 0.0f));

    const glm::mat4 view_projection = scene.camera.viewProjection();
    const std::span<const glm::mat4> view_projection_span(
        &view_projection, 1);
    for (const NodeDraw& draw : scene.node_draws) {
        const std::span<const glm::mat4> world_span(
            &scene.world_transforms[static_cast<size_t>(draw.node)], 1);
        for (const loom::MaterialOwner& material : draw.materials) {
            (void)material.get()->setUniform(
                1, std::as_bytes(world_span));
            (void)material.get()->setUniform(
                2, std::as_bytes(view_projection_span));
        }
    }
}

void drawSceneGraph(const SceneGraphScene& scene,
                    loom::CommandBuffer& command_buffer) {
    for (const NodeDraw& draw : scene.node_draws) {
        const loom::Mesh& mesh = *draw.mesh.get();
        command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
        command_buffer.bindIndexBuffer(mesh.indexBuffer());
        const loom::GltfNode& node =
            scene.data.nodes[static_cast<size_t>(draw.node)];
        const loom::GltfNodeMesh& node_mesh =
            scene.data.meshes[static_cast<size_t>(node.mesh)];
        for (size_t i = 0; i < node_mesh.primitives.size(); ++i) {
            command_buffer.bindMaterial(
                draw.materials[i].view(), mesh.vertexLayout());
            command_buffer.drawIndexed(
                node_mesh.primitives[i].index_count, 1,
                node_mesh.primitives[i].first_index);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string mode_name = "basic";
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/model/dragon.glb";

    CLI::App app{"Loom glTF Viewer sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name, "Viewer mode: basic|materials|scene");
    app.add_option("--model", model_path, "glTF / GLB model path");
    CLI11_PARSE(app, argc, argv);

    Mode active_mode = Mode::Basic;
    if (!parseMode(mode_name, active_mode)) {
        std::fprintf(stderr,
                     "invalid --mode '%s' (expected basic, materials or "
                     "scene)\n",
                     mode_name.c_str());
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: glTF Viewer",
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

    auto white_result = createSolidTexture(
        renderer, 255, 255, 255, 255, loom::TextureFormat::RGBA8_SRGB);
    auto black_result = createSolidTexture(
        renderer, 0, 0, 0, 255, loom::TextureFormat::RGBA8_SRGB);
    auto flat_normal_result = createSolidTexture(
        renderer, 128, 128, 255, 255, loom::TextureFormat::RGBA8_UNORM);
    if (!white_result || !black_result || !flat_normal_result) {
        std::fprintf(stderr, "failed to create fallback textures\n");
        return 1;
    }
    loom::TextureOwner white = std::move(*white_result);
    loom::TextureOwner black = std::move(*black_result);
    loom::TextureOwner flat_normal = std::move(*flat_normal_result);

    BasicScene basic;
    if (!setupBasic(renderer, model_path, basic)) {
        return 1;
    }

    MaterialsScene materials;
    if (!setupMaterials(renderer, model_path, white.view(), black.view(),
                        flat_normal.view(), materials)) {
        return 1;
    }

    SceneGraphScene scene_graph;
    if (!setupSceneGraph(renderer, model_path, white.view(), scene_graph)) {
        return 1;
    }

    renderer.setCamera(&basic.camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "glTF Viewer",
            "Keys 1-3: basic / materials / scene",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("gltf_viewer", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                switch (active_mode) {
                    case Mode::Basic:
                        drawBasic(basic, command_buffer);
                        break;
                    case Mode::Materials:
                        drawMaterials(materials, command_buffer);
                        break;
                    case Mode::Scene:
                        drawSceneGraph(scene_graph, command_buffer);
                        break;
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const uint32_t width = window.width();
            const uint32_t height = window.height();
            const float aspect =
                static_cast<float>(width) / static_cast<float>(height);

            if (window.keyState(loom::Key::Num1).pressed) {
                active_mode = Mode::Basic;
            }
            if (window.keyState(loom::Key::Num2).pressed) {
                active_mode = Mode::Materials;
            }
            if (window.keyState(loom::Key::Num3).pressed) {
                active_mode = Mode::Scene;
            }

            updateBasic(basic, aspect, time);
            updateMaterials(materials, width, height, time);
            updateSceneGraph(scene_graph, time, width, height);

            return hud.update(renderer, context, width, height, hud_error);
        });
}
