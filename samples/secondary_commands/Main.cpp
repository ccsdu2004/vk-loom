#include <loom/Loom.h>
#include <loom/internal/Buffer.h>

#include <CLI/CLI.hpp>

#include <vulkan/vulkan.h>

#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_SECONDARY_SHADER_DIR
#define LOOM_SECONDARY_SHADER_DIR "shaders"
#endif

namespace {

struct Recorded {
    loom::RecordedCommandsOwner commands;
    loom::MaterialOwner        material;
    loom::BufferOwner          output;
    uint32_t                   value = 0;
};

bool setup(loom::Renderer& renderer, Recorded& recorded, uint32_t value) {
    auto buffer = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = sizeof(uint32_t),
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    });
    if (!buffer) {
        std::fprintf(stderr, "createBuffer failed: %s\n",
                     buffer.error().message.c_str());
        return false;
    }
    recorded.output = std::move(*buffer);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader =
            std::string(LOOM_SECONDARY_SHADER_DIR) + "/write.comp.spv",
        .storage_buffers = {{0}},
        .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
    });
    if (!material) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material.error().message.c_str());
        return false;
    }
    recorded.material = std::move(*material);
    recorded.value = value;

    if (auto result = recorded.material.get()->setStorage(
            0, recorded.output.view());
        !result) {
        std::fprintf(stderr, "setStorage failed: %s\n",
                     result.error().message.c_str());
        return false;
    }
    const std::span<const uint32_t> value_span(&value, 1);
    if (auto result = recorded.material.get()->setPushConstants(
            std::as_bytes(value_span));
        !result) {
        std::fprintf(stderr, "setPushConstants failed: %s\n",
                     result.error().message.c_str());
        return false;
    }

    auto commands = renderer.createRecordedCommands();
    if (!commands) {
        std::fprintf(stderr, "createRecordedCommands failed: %s\n",
                     commands.error().message.c_str());
        return false;
    }
    recorded.commands = std::move(*commands);

    auto recorded_ok = renderer.recordCommands(
        recorded.commands.view(),
        [&recorded](loom::CommandBuffer& command_buffer,
                    const loom::FrameParams&) {
            if (auto* compute = command_buffer.computeCommands()) {
                compute->bindComputeMaterial(recorded.material.view());
                compute->dispatch(1, 1, 1);
            }
        });
    if (!recorded_ok) {
        std::fprintf(stderr, "recordCommands failed: %s\n",
                     recorded_ok.error().message.c_str());
        return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom secondary_commands sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Secondary Command Buffers",
        .width = 960,
        .height = 640,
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

    Recorded first;
    Recorded second;
    if (!setup(renderer, first, 0x11111111u) ||
        !setup(renderer, second, 0x22222222u)) {
        return 1;
    }

    renderer.graph().clear();
    renderer.graph().addPass("secondary_compute", [&](loom::PassBuilder& builder) {
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            if (auto* secondary = command_buffer.secondaryCommands()) {
                secondary->executeCommands(first.commands.view());
                secondary->executeCommands(second.commands.view());
            }
        });
    });
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        renderer.beginFrame();
        renderer.endFrame();
        ++rendered;
    }

    const auto* first_value =
        static_cast<const uint32_t*>(first.output.get()->mappedData());
    const auto* second_value =
        static_cast<const uint32_t*>(second.output.get()->mappedData());
    std::printf("first=0x%08X second=0x%08X\n", *first_value, *second_value);
    return 0;
}
