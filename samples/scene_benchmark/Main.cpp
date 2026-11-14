#include <loom/Loom.h>
#include <loom/builtin/Meshes.h>
#include <loom/policy/PresentPolicy.h>

#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_BENCH_SHADER_DIR
#define LOOM_BENCH_SHADER_DIR "shaders"
#endif

namespace {

std::vector<loom::RenderItem> buildScene(loom::MeshHandle mesh,
                                         loom::MaterialHandle material,
                                         uint32_t item_count) {
    const uint32_t side =
        static_cast<uint32_t>(std::ceil(std::sqrt(item_count)));
    const float spacing = 0.09f;
    const float origin =
        -0.5f * spacing * static_cast<float>(side > 0 ? side - 1 : 0);

    std::vector<loom::RenderItem> items;
    items.reserve(item_count);
    for (uint32_t index = 0; index < item_count; ++index) {
        const uint32_t column = index % side;
        const uint32_t row = index / side;

        loom::RenderItem item;
        item.mesh = mesh;
        item.material = material;
        const glm::vec3 position(origin + static_cast<float>(column) * spacing,
                                 origin + static_cast<float>(row) * spacing,
                                 -0.02f * static_cast<float>(index % 7));
        item.world_transform =
            glm::translate(glm::mat4(1.0f), position) *
            glm::scale(glm::mat4(1.0f), glm::vec3(0.04f));
        items.push_back(item);
    }
    return items;
}

bool runBenchmark(loom::Window& window, loom::Profile profile,
                  uint32_t item_count, uint32_t frame_count,
                  const char* label) {
    profile.present = loom::createUnlimitedPresentPolicy();

    auto renderer_result = loom::Renderer::create(window, std::move(profile));
    if (!renderer_result) {
        std::fprintf(stderr, "%s: Renderer::create failed: %s\n", label,
                     renderer_result.error().message.c_str());
        return false;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 6.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(loom::builtin::meshes::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "%s: createMesh failed: %s\n", label,
                     mesh_result.error().message.c_str());
        return false;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = std::string(LOOM_BENCH_SHADER_DIR) + "/bench.vert.spv",
        .fragment_shader =
            std::string(LOOM_BENCH_SHADER_DIR) + "/bench.frag.spv",
        .uniform_buffers = {{2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .storage_buffers = {{3}},
        .item_transform_buffer_binding = 3,
        .requires_depth = true,
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "%s: createMaterial failed: %s\n", label,
                     material_result.error().message.c_str());
        return false;
    }
    auto material = std::move(*material_result);

    const std::vector<loom::RenderItem> items =
        buildScene(mesh.view(), material.view(), item_count);

    const uint32_t warmup_frames = 10;
    double total_ms = 0.0;
    uint32_t timed_frames = 0;

    for (uint32_t frame = 0; frame < warmup_frames + frame_count; ++frame) {
        (void)renderer.beginFrame();

        // Measure CPU-side frame work only (cull + record + queue submit);
        // the fence wait lives in beginFrame and is excluded.
        const auto start = std::chrono::steady_clock::now();
        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        if (!material.get()->setUniform(2,
                                        std::as_bytes(view_projection_span))) {
            std::fprintf(stderr, "%s: setUniform failed\n", label);
            return false;
        }
        renderer.submit(items);
        renderer.endFrame();

        const auto end = std::chrono::steady_clock::now();
        if (frame >= warmup_frames) {
            total_ms +=
                std::chrono::duration<double, std::milli>(end - start).count();
            ++timed_frames;
        }
    }

    const double average_ms =
        timed_frames > 0 ? total_ms / static_cast<double>(timed_frames) : 0.0;
    const double micros_per_item =
        item_count > 0 ? average_ms * 1000.0 / static_cast<double>(item_count)
                       : 0.0;
    const double gpu_ms =
        static_cast<double>(renderer.gpuFrameTimeSeconds()) * 1000.0;
    std::printf(
        "%-32s items=%6u frames=%4u cpu=%8.3f ms (%7.3f us/item) "
        "gpu_last=%7.3f ms\n",
        label, item_count, timed_frames, average_ms, micros_per_item,
        gpu_ms);
    for (const loom::GpuPassTiming& timing : renderer.gpuPassTimings()) {
        std::printf("  pass %-20s gpu=%7.3f ms\n", timing.name.c_str(),
                    static_cast<double>(timing.seconds) * 1000.0);
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    uint32_t items = 2048;
    uint32_t frames = 60;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--items") == 0 && i + 1 < argc) {
            items = static_cast<uint32_t>(std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = static_cast<uint32_t>(std::atoi(argv[++i]));
        }
    }
    if (items == 0 || frames == 0) {
        std::fprintf(stderr, "items and frames must be non-zero\n");
        return 1;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Scene Benchmark",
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

    std::printf("Loom scene benchmark: %u items, %u timed frames\n", items,
                frames);
    bool cpu_ok = runBenchmark(window, loom::Profile::Simple(), items, frames,
                               "Simple + CpuSorted");
    bool gpu_ok = runBenchmark(window, loom::Profile::LargeScene(), items,
                               frames, "LargeScene + GpuDriven + GpuCull");

    return cpu_ok && gpu_ok ? 0 : 1;
}
