#include <loom/Loom.h>
#include <loom/builtin/Meshes.h>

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

constexpr float kPi = 3.14159265359f;

loom::MeshData makeSphere(uint32_t stacks, uint32_t slices, float radius) {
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

loom::MeshData makeFullscreenQuad() {
    const glm::vec3 positions[4] = {
        {-1.0f, -1.0f, 0.0f},
        {1.0f, -1.0f, 0.0f},
        {1.0f, 1.0f, 0.0f},
        {-1.0f, 1.0f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 1.0f},
        {1.0f, 1.0f},
        {1.0f, 0.0f},
        {0.0f, 0.0f},
    };
    loom::MeshData mesh = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    mesh.indices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

struct GlowItem {
    glm::vec3          position;
    float              radius;
    glm::vec4          color;
    float              intensity;
    loom::MaterialOwner material;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom bloom sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Bloom",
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

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 2.6f, 8.0f), glm::vec3(0.0f, 0.2f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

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

    auto fullscreen_result = renderer.createMesh(makeFullscreenQuad());
    if (!fullscreen_result) {
        std::fprintf(stderr, "createMesh (fullscreen) failed: %s\n",
                     fullscreen_result.error().message.c_str());
        return 1;
    }
    auto fullscreen_mesh = std::move(*fullscreen_result);

    const auto create_scene_material =
        [&](const glm::vec4& tint, const glm::vec4& emissive) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_BLOOM_SHADER_DIR) + "/scene.vert.spv",
            .fragment_shader =
                std::string(LOOM_BLOOM_SHADER_DIR) + "/scene.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                {4, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                         material.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint_span(&tint, 1);
        const std::span<const glm::vec4> emissive_span(&emissive, 1);
        (void)material->get()->setUniform(3, std::as_bytes(tint_span));
        (void)material->get()->setUniform(4, std::as_bytes(emissive_span));
        return std::move(*material);
    };

    loom::MaterialOwner ground_material = create_scene_material(
        glm::vec4(0.15f, 0.16f, 0.19f, 1.0f), glm::vec4(0.0f));
    if (!ground_material) {
        return 1;
    }

    const std::array<glm::vec3, 3> glow_positions = {
        glm::vec3(-2.8f, 0.15f, 0.0f),
        glm::vec3(0.0f, 0.35f, -0.6f),
        glm::vec3(2.8f, 0.05f, 0.4f),
    };
    const std::array<glm::vec4, 3> glow_colors = {
        glm::vec4(1.0f, 0.42f, 0.16f, 1.0f),
        glm::vec4(0.28f, 0.68f, 1.0f, 1.0f),
        glm::vec4(1.0f, 0.24f, 0.72f, 1.0f),
    };
    const std::array<float, 3> glow_intensities = {4.0f, 3.4f, 3.0f};

    std::vector<GlowItem> glows;
    glows.reserve(glow_positions.size());
    for (size_t i = 0; i < glow_positions.size(); ++i) {
        const glm::vec4 tint = glow_colors[i] * 0.22f;
        const glm::vec4 emissive(
            glm::vec3(glow_colors[i]) * glow_intensities[i], 1.0f);
        glows.push_back(GlowItem{
            glow_positions[i], 0.9f, glow_colors[i], glow_intensities[i],
            create_scene_material(tint, emissive)});
        if (!glows.back().material) {
            return 1;
        }
    }

    loom::SamplerDesc linear_sampler;
    linear_sampler.min_filter = loom::FilterMode::Linear;
    linear_sampler.mag_filter = loom::FilterMode::Linear;
    linear_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    linear_sampler.address_u = loom::AddressMode::ClampToEdge;
    linear_sampler.address_v = loom::AddressMode::ClampToEdge;

    const std::string vertex_shader =
        std::string(LOOM_BLOOM_SHADER_DIR) + "/fullscreen.vert.spv";
    const auto create_fullscreen_material =
        [&](const std::string& fragment_shader,
            std::vector<loom::ImageViewDesc> images,
            std::vector<loom::UniformBufferDesc> uniforms) {
        return renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = vertex_shader,
            .fragment_shader =
                std::string(LOOM_BLOOM_SHADER_DIR) + "/" + fragment_shader,
            .uniform_buffers = std::move(uniforms),
            .image_views = std::move(images),
            .cull_mode = loom::CullMode::None,
        });
    };

    auto bright_result = create_fullscreen_material(
        "bright.frag.spv", {{0, 1, linear_sampler}}, {});
    auto blur_h_result = create_fullscreen_material(
        "blur.frag.spv", {{0, 1, linear_sampler}},
        {{1, static_cast<uint32_t>(sizeof(glm::vec2))}});
    auto blur_v_result = create_fullscreen_material(
        "blur.frag.spv", {{0, 1, linear_sampler}},
        {{1, static_cast<uint32_t>(sizeof(glm::vec2))}});
    auto composite_result = create_fullscreen_material(
        "composite.frag.spv",
        {{0, 1, linear_sampler}, {7, 1, linear_sampler}}, {});
    if (!bright_result || !blur_h_result || !blur_v_result ||
        !composite_result) {
        std::fprintf(stderr, "failed to create postprocess materials\n");
        return 1;
    }
    loom::MaterialOwner bright_material = std::move(*bright_result);
    loom::MaterialOwner blur_h_material = std::move(*blur_h_result);
    loom::MaterialOwner blur_v_material = std::move(*blur_v_result);
    loom::MaterialOwner composite_material = std::move(*composite_result);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Bloom",
            "Test: emissive spheres bloom while the ground stays readable",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    const auto draw_fullscreen =
        [&](loom::CommandBuffer& command_buffer,
            loom::MaterialHandle material) {
            const loom::Mesh& mesh = *fullscreen_mesh.get();
            command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
            command_buffer.bindIndexBuffer(mesh.indexBuffer());
            command_buffer.bindMaterial(material, mesh.vertexLayout());
            command_buffer.drawIndexed(
                static_cast<uint32_t>(mesh.indexCount()));
        };

    loom::TextureHandle scene_color;
    loom::TextureHandle bright_color;
    loom::TextureHandle blur_h_color;
    loom::TextureHandle blur_v_color;

    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        scene_color = builder.createTexture(
            "scene_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{depth});
        builder.submitItems();
    });
    renderer.graph().addPass("bright", [&](loom::PassBuilder& builder) {
        bright_color = builder.createTexture(
            "bright_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.read(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{bright_color});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_fullscreen(command_buffer, bright_material.view());
            });
    });
    renderer.graph().addPass("blur_h", [&](loom::PassBuilder& builder) {
        blur_h_color = builder.createTexture(
            "blur_h_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.read(loom::ResourceHandle{bright_color});
        builder.write(loom::ResourceHandle{blur_h_color});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_fullscreen(command_buffer, blur_h_material.view());
            });
    });
    renderer.graph().addPass("blur_v", [&](loom::PassBuilder& builder) {
        blur_v_color = builder.createTexture(
            "blur_v_color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA16_FLOAT});
        builder.read(loom::ResourceHandle{blur_h_color});
        builder.write(loom::ResourceHandle{blur_v_color});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_fullscreen(command_buffer, blur_v_material.view());
            });
    });
    renderer.graph().addPass("composite", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{scene_color});
        builder.read(loom::ResourceHandle{blur_v_color});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_fullscreen(command_buffer, composite_material.view());
                hud.draw(command_buffer);
            });
    });

    (void)bright_material.get()->setTexture(0, scene_color);
    (void)blur_h_material.get()->setTexture(0, bright_color);
    (void)blur_v_material.get()->setTexture(0, blur_h_color);
    (void)composite_material.get()->setTexture(0, scene_color);
    (void)composite_material.get()->setTexture(7, blur_v_color);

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
                glm::vec3(std::sin(orbit) * 8.0f, 2.6f,
                          std::cos(orbit) * 8.0f),
                glm::vec3(0.0f, 0.2f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            (void)ground_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            for (GlowItem& item : glows) {
                (void)item.material.get()->setUniform(
                    2, std::as_bytes(vp_span));
            }

            glm::mat4 ground = glm::translate(
                glm::mat4(1.0f), glm::vec3(0.0f, -1.0f, 0.0f));
            ground = glm::scale(ground, glm::vec3(20.0f, 0.1f, 20.0f));
            renderer.draw(cube, ground_material, ground);

            for (size_t i = 0; i < glows.size(); ++i) {
                GlowItem& item = glows[i];
                const float bob =
                    0.12f * std::sin(time * 1.4f + static_cast<float>(i));
                glm::mat4 world = glm::translate(
                    glm::mat4(1.0f),
                    item.position + glm::vec3(0.0f, bob, 0.0f));
                world = glm::scale(world, glm::vec3(item.radius / 0.9f));
                renderer.draw(sphere, item.material, world);
            }

            const glm::vec2 texel_h(
                1.0f / static_cast<float>(window.width()), 0.0f);
            const glm::vec2 texel_v(
                0.0f, 1.0f / static_cast<float>(window.height()));
            const std::span<const glm::vec2> texel_h_span(&texel_h, 1);
            const std::span<const glm::vec2> texel_v_span(&texel_v, 1);
            (void)blur_h_material.get()->setUniform(
                1, std::as_bytes(texel_h_span));
            (void)blur_v_material.get()->setUniform(
                1, std::as_bytes(texel_v_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
