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
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

struct MaterialEntry {
    loom::MaterialOwner              material;
    std::vector<loom::TextureOwner>  textures;
};

int textureImageIndex(const loom::GltfSceneData& scene,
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

loom::SamplerDesc samplerFor(const loom::GltfSceneData& scene,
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

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string model_path =
        std::string(LOOM_DATA_DIR) + "/model/dragon.glb";
    CLI::App app{"Loom gltf_materials sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--model", model_path, "glTF / GLB model path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: glTF Materials",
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

    auto imported_result = loom::importGltfScene(model_path);
    if (!imported_result) {
        std::fprintf(stderr, "importGltfScene failed: %s\n",
                     imported_result.error().message.c_str());
        return 1;
    }
    auto imported = std::move(*imported_result);

    auto mesh_result = renderer.createMesh(std::move(imported.mesh));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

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

        const auto albedo_sampler = samplerFor(imported, albedo_info);
        const auto normal_sampler = samplerFor(imported, source.normal_texture);
        const auto occlusion_sampler =
            samplerFor(imported, source.occlusion_texture);
        const auto emissive_sampler =
            samplerFor(imported, source.emissive_texture);

        loom::MaterialDesc desc;
        desc.vertex_shader =
            std::string(LOOM_GLTF_MATERIALS_SHADER_DIR) + "/material.vert.spv";
        desc.fragment_shader =
            std::string(LOOM_GLTF_MATERIALS_SHADER_DIR) + "/material.frag.spv";
        desc.uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
            {5, static_cast<uint32_t>(sizeof(glm::vec4))},
            {6, static_cast<uint32_t>(sizeof(glm::vec4))},
        };
        desc.image_views = {
            {0, 1, albedo_sampler},
            {7, 1, normal_sampler},
            {8, 1, occlusion_sampler},
            {9, 1, emissive_sampler},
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
            0, albedo_info, loom::TextureFormat::RGBA8_SRGB, white.view());
        auto normal = bind_texture(
            7, source.normal_texture, loom::TextureFormat::RGBA8_UNORM,
            flat_normal.view());
        auto occlusion = bind_texture(
            8, source.occlusion_texture, loom::TextureFormat::RGBA8_UNORM,
            white.view());
        auto emissive = bind_texture(
            9, source.emissive_texture, loom::TextureFormat::RGBA8_SRGB,
            black.view());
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

    std::vector<MaterialEntry> materials;
    materials.reserve(imported.materials.size());
    for (const loom::GltfMaterial& material : imported.materials) {
        auto entry = create_material(material);
        if (!entry) {
            std::fprintf(stderr, "createMaterial failed: %s\n",
                         entry.error().message.c_str());
            return 1;
        }
        materials.push_back(std::move(*entry));
    }

    auto fallback_entry = create_material(loom::GltfMaterial{});
    if (!fallback_entry) {
        std::fprintf(stderr, "fallback material failed: %s\n",
                     fallback_entry.error().message.c_str());
        return 1;
    }
    MaterialEntry fallback = std::move(*fallback_entry);

    const loom::BoundingBox& bounds = mesh.get()->localBounds();
    const glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
    const float radius =
        std::max(glm::length(bounds.max - bounds.min) * 0.5f, 0.5f);
    const float distance = radius * 2.1f;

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
            renderer, "glTF Materials",
            "Test: imported diffuse, normal, occlusion and emissive maps",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    const auto material_for = [&](const loom::GltfPrimitive& primitive)
        -> loom::MaterialHandle {
        if (primitive.material >= 0 &&
            static_cast<size_t>(primitive.material) < materials.size()) {
            return materials[static_cast<size_t>(primitive.material)]
                .material.view();
        }
        return fallback.material.view();
    };

    renderer.graph().clear();
    renderer.graph().addPass("gltf_materials", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& draw_mesh = *mesh.get();
                command_buffer.bindVertexBuffer(
                    0, draw_mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(draw_mesh.indexBuffer());
                for (const loom::GltfPrimitive& primitive :
                     imported.primitives) {
                    command_buffer.bindMaterial(
                        material_for(primitive), draw_mesh.vertexLayout());
                    command_buffer.drawIndexed(
                        primitive.index_count, 1, primitive.first_index);
                }
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.18f * std::sin(time * 0.20f);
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
            const glm::vec4 camera_position(camera.position(), 1.0f);
            const std::span<const glm::vec4> camera_span(
                &camera_position, 1);

            for (MaterialEntry& entry : materials) {
                (void)entry.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
                (void)entry.material.get()->setUniform(
                    6, std::as_bytes(camera_span));
            }
            (void)fallback.material.get()->setUniform(
                2, std::as_bytes(vp_span));
            (void)fallback.material.get()->setUniform(
                6, std::as_bytes(camera_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
