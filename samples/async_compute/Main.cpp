#include <loom/Loom.h>

#include <vulkan/vulkan.h>

#include <CLI/CLI.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int dispatches = 4;
    bool benchmark = false;
    CLI::App app{"Loom async_compute sample"};
    app.add_option("--frames", dispatches,
                   "Number of asynchronous compute dispatches");
    app.add_flag("--benchmark", benchmark,
                 "Compare compute-queue and graphics-queue submission");
    CLI11_PARSE(app, argc, argv);

    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    const loom::DeviceCapabilities& capabilities = renderer.capabilities();
    if (!capabilities.compute) {
        std::printf("async_compute: compute is not supported, skipping\n");
        return 0;
    }
    std::printf("async_compute: dedicated compute queue = %s\n",
                capabilities.dedicated_compute_queue ? "yes" : "no");

    constexpr uint32_t kElementCount = 256;
    std::vector<float> initial(kElementCount, 0.0f);
    auto buffer_result = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = static_cast<uint64_t>(initial.size() *
                                                sizeof(float)),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        },
        std::as_bytes(std::span<const float>(initial)));
    if (!buffer_result) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     buffer_result.error().message.c_str());
        return 1;
    }
    auto buffer = std::move(*buffer_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader =
            std::string(LOOM_ASYNC_COMPUTE_SHADER_DIR) + "/fill.comp.spv",
        .storage_buffers = {{0}},
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);
    if (auto bound = material.get()->setStorage(0, buffer.view()); !bound) {
        std::fprintf(stderr, "setStorage failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    const int count = dispatches > 0 ? dispatches : 1;
    const auto run = [&](bool async) {
        renderer.graph().clear();
        renderer.graph().addPass(
            "async_compute", [&](loom::PassBuilder& builder) {
                if (async) {
                    builder.setComputeQueue();
                }
                builder.setCallback(
                    [&](loom::CommandBuffer& command_buffer,
                        const loom::FrameParams&) {
                        loom::ComputeCommands& compute =
                            *command_buffer.computeCommands();
                        compute.bindComputeMaterial(material.view());
                        compute.dispatch((kElementCount + 63) / 64);
                    });
            });
        const auto start = std::chrono::steady_clock::now();
        for (int index = 0; index < count; ++index) {
            renderer.beginFrame();
            renderer.endFrame();
        }
        loom::detail::rendererWaitIdle(renderer);
        const auto end = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::milli>(end - start).count();
    };

    if (benchmark) {
        const double graphics_ms = run(false);
        const double compute_ms = run(true);
        std::printf(
            "async_compute benchmark: graphics=%.3f ms, compute=%.3f ms "
            "(%d frames, %u elements)\n",
            graphics_ms, compute_ms, count, kElementCount);
    } else {
        (void)run(true);
        std::printf(
            "async_compute: %d graph compute pass(es), %u elements\n", count,
            kElementCount);
    }
    return 0;
}
