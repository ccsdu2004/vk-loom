#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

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

namespace {

loom::MaterialOwner createMaterial(loom::Renderer& renderer,
                                   loom::BlendMode blend_mode,
                                   bool depth_write, const glm::vec4& tint) {
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_PIPELINE_CACHE_SHADER_DIR) + "/object.vert.spv",
        .fragment_shader =
            std::string(LOOM_PIPELINE_CACHE_SHADER_DIR) + "/object.frag.spv",
        .uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .depth_write = depth_write,
        .blend_mode = blend_mode,
        .cull_mode = loom::CullMode::Back,
    });
    if (!material) {
        return {};
    }
    const std::span<const glm::vec4> tint_span(&tint, 1);
    (void)material->get()->setUniform(3, std::as_bytes(tint_span));
    return std::move(*material);
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string cache_path = "pipeline_cache.bin";
    CLI::App app{"Loom pipeline cache sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--cache", cache_path,
                   "Pipeline cache file to load/save");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Pipeline Cache",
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

    if (auto loaded = renderer.loadPipelineCache(cache_path); loaded) {
        std::printf("pipeline cache loaded from %s\n", cache_path.c_str());
    } else {
        std::printf("pipeline cache not loaded (%s); starting fresh\n",
                    loaded.error().message.c_str());
    }

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    std::vector<loom::MaterialOwner> materials;
    materials.push_back(createMaterial(
        renderer, loom::BlendMode::Opaque, true,
        glm::vec4(0.95f, 0.52f, 0.22f, 1.0f)));
    materials.push_back(createMaterial(
        renderer, loom::BlendMode::AlphaBlend, false,
        glm::vec4(0.25f, 0.62f, 0.95f, 0.6f)));
    materials.push_back(createMaterial(
        renderer, loom::BlendMode::Additive, false,
        glm::vec4(0.45f, 0.95f, 0.5f, 0.8f)));
    for (const loom::MaterialOwner& material : materials) {
        if (!material) {
            std::fprintf(stderr, "createMaterial failed\n");
            return 1;
        }
    }

    std::vector<glm::mat4> base_models = {
        glm::translate(glm::mat4(1.0f), glm::vec3(-1.8f, 0.0f, 0.0f)),
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.2f, 0.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(1.15f)),
        glm::translate(glm::mat4(1.0f), glm::vec3(1.8f, -0.1f, 0.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(0.9f)),
    };

    loom::Camera camera;
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 2.6f, 7.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::samples::SampleHud hud;
    std::string hud_error;
    if (!hud.initialize(
            renderer, "Pipeline Cache",
            "Test: run again with the same --cache to reuse compiled pipelines",
            LOOM_TEXT_SHADER_DIR, hud_error)) {
        std::fprintf(stderr, "SampleHud::initialize failed: %s\n",
                     hud_error.c_str());
        return 1;
    }

    const int result = loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float orbit = 0.22f * std::sin(time * 0.14f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 7.0f, 2.6f,
                          std::cos(orbit) * 7.0f),
                glm::vec3(0.0f, 0.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            for (size_t index = 0; index < materials.size(); ++index) {
                (void)materials[index].get()->setUniform(
                    2, std::as_bytes(vp_span));
                const glm::mat4 model = glm::rotate(
                    base_models[index], time * (0.35f + 0.12f * index),
                    glm::vec3(0.0f, 1.0f, 0.0f));
                renderer.draw(mesh.view(), materials[index].view(), model);
            }
            return hud.update(renderer, context, window.width(),
                              window.height(), hud_error);
        });

    const size_t cache_size = renderer.pipelineCacheSize();
    const size_t pipeline_count = renderer.pipelineCount();
    if (auto saved = renderer.savePipelineCache(cache_path); saved) {
        std::printf("saved %zu pipeline(s), %zu-byte cache to %s\n",
                    pipeline_count, cache_size, cache_path.c_str());
    } else {
        std::fprintf(stderr, "savePipelineCache failed: %s\n",
                     saved.error().message.c_str());
    }
    return result;
}
