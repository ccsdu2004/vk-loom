#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/builtin/Meshes.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/SampleHud.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>

namespace {

constexpr uint32_t kSegments = 96;
constexpr float kSize = 6.0f;
constexpr uint32_t kTargets = 3;

struct TargetSample {
    float height;
    float dx;
    float dz;
};

TargetSample target0(float x, float z) {
    const float a = x * 2.1f;
    const float b = z * 1.9f;
    return TargetSample{0.35f * std::sin(a) * std::cos(b),
                        0.35f * 2.1f * std::cos(a) * std::cos(b),
                        -0.35f * 1.9f * std::sin(a) * std::sin(b)};
}

TargetSample target1(float x, float z) {
    const float r2 = x * x + z * z;
    const float bump = 0.65f * std::exp(-r2 * 0.85f);
    return TargetSample{bump, bump * -1.70f * x, bump * -1.70f * z};
}

TargetSample target2(float x, float z) {
    const float a = x * 4.5f + z * 3.2f;
    const float b = x * 2.8f - z * 4.1f;
    return TargetSample{0.22f * std::sin(a) + 0.15f * std::cos(b),
                        0.22f * 4.5f * std::cos(a) -
                            0.15f * 2.8f * std::sin(b),
                        0.22f * 3.2f * std::cos(a) +
                            0.15f * 4.1f * std::sin(b)};
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/abstract-006.png";
    CLI::App app{"Loom morph_target sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path, "Albedo texture path");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Morph Target",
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

    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Linear;
    sampler.mag_filter = loom::FilterMode::Linear;
    sampler.address_u = loom::AddressMode::Repeat;
    sampler.address_v = loom::AddressMode::Repeat;

    loom::builtin::meshes::PrimitiveOptions plane;
    plane.type = loom::builtin::meshes::PrimitiveType::Plane;
    plane.width = kSize;
    plane.depth = kSize;
    plane.segments_x = kSegments;
    plane.segments_z = kSegments;
    auto mesh_result = renderer.createMesh(
        loom::builtin::meshes::makePrimitive(plane));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    const uint32_t vertex_count = (kSegments + 1) * (kSegments + 1);
    std::vector<glm::vec4> target_data;
    target_data.reserve(static_cast<size_t>(kTargets) * vertex_count * 2);
    for (uint32_t target = 0; target < kTargets; ++target) {
        for (uint32_t z = 0; z <= kSegments; ++z) {
            const float v = static_cast<float>(z) /
                            static_cast<float>(kSegments);
            for (uint32_t x = 0; x <= kSegments; ++x) {
                const float u = static_cast<float>(x) /
                                static_cast<float>(kSegments);
                const float wx = (u - 0.5f) * kSize;
                const float wz = (v - 0.5f) * kSize;
                TargetSample sample{};
                if (target == 0) {
                    sample = target0(wx, wz);
                } else if (target == 1) {
                    sample = target1(wx, wz);
                } else {
                    sample = target2(wx, wz);
                }
                const glm::vec3 normal = glm::normalize(
                    glm::vec3(-sample.dx, 1.0f, -sample.dz));
                target_data.emplace_back(0.0f, sample.height, 0.0f, 0.0f);
                target_data.emplace_back(normal.x, normal.y - 1.0f,
                                         normal.z, 0.0f);
            }
        }
    }

    auto target_buffer_result = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = target_data.size() * sizeof(glm::vec4),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT},
        std::as_bytes(std::span<const glm::vec4>(target_data)));
    if (!target_buffer_result) {
        std::fprintf(stderr, "createBuffer (targets) failed: %s\n",
                     target_buffer_result.error().message.c_str());
        return 1;
    }
    auto target_buffer = std::move(*target_buffer_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_MORPH_SHADER_DIR) + "/morph.vert.spv",
        .fragment_shader =
            std::string(LOOM_MORPH_SHADER_DIR) + "/morph.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
            {6, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .storage_buffers = {{0}},
        .image_views = {{5, 1, sampler}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    (void)material.get()->setStorage(0, target_buffer.view());

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 4.5f, 9.0f), glm::vec3(0.0f, 0.2f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);
    (void)material.get()->setTexture(5, albedo_texture->view());

    const glm::mat4 identity(1.0f);
    const std::span<const glm::mat4> identity_span(&identity, 1);
    (void)material.get()->setUniform(1, std::as_bytes(identity_span));
    const glm::vec4 info(static_cast<float>(vertex_count),
                         static_cast<float>(kTargets), 0.0f, 0.0f);
    const std::span<const glm::vec4> info_span(&info, 1);
    (void)material.get()->setUniform(4, std::as_bytes(info_span));
    const glm::vec4 tint(0.82f, 0.88f, 0.78f, 1.0f);
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material.get()->setUniform(6, std::as_bytes(tint_span));

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Morph Target",
            "Test: three target deltas blend with animated weights",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("morph", [&](loom::PassBuilder& builder) {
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
                command_buffer.bindMaterial(material.view(),
                                            draw_mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<uint32_t>(draw_mesh.indexCount()));
                hud.draw(command_buffer);
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.24f * std::sin(time * 0.18f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 9.0f, 4.5f,
                          std::cos(orbit) * 9.0f),
                glm::vec3(0.0f, 0.2f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            glm::vec4 weights(
                0.5f + 0.5f * std::sin(time * 0.80f),
                0.5f + 0.5f * std::sin(time * 0.62f + 2.1f),
                0.5f + 0.5f * std::sin(time * 0.74f + 4.2f),
                0.0f);
            const float sum = weights.x + weights.y + weights.z;
            if (sum > 0.0f) {
                weights /= sum;
            }
            const std::span<const glm::vec4> weights_span(&weights, 1);
            (void)material.get()->setUniform(
                3, std::as_bytes(weights_span));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            (void)material.get()->setUniform(2, std::as_bytes(vp_span));

            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });
}
