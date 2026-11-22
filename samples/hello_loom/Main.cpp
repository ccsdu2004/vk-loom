#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_HELLO_SHADER_DIR
#define LOOM_HELLO_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom hello_loom sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Hello Loom",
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

    auto mesh_result =
        renderer.createMesh(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "create_mesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_HELLO_SHADER_DIR) + "/triangle.vert.spv",
        .fragment_shader =
            std::string(LOOM_HELLO_SHADER_DIR) + "/triangle.frag.spv",
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "create_material failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    // Compute pass: write a value into a graph-owned storage buffer, bind it
    // to the compute material, and dispatch once per frame.
    auto compute_material_result = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader =
            std::string(LOOM_HELLO_SHADER_DIR) + "/write_value.comp.spv",
        .storage_buffers = {{0}},
        .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
    });
    if (!compute_material_result) {
        std::fprintf(stderr, "create_compute_material failed: %s\n",
                     compute_material_result.error().message.c_str());
        return 1;
    }
    auto compute_material = std::move(*compute_material_result);

    const uint32_t compute_value = 0x12345678u;
    auto pushed = compute_material.get()->setPushConstants(
        std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(&compute_value),
            sizeof(compute_value)));
    if (!pushed) {
        std::fprintf(stderr, "setPushConstants failed: %s\n",
                     pushed.error().message.c_str());
        return 1;
    }

    loom::BufferHandle compute_output;
    renderer.graph().clear();
    renderer.graph().addPass("compute", [&](loom::PassBuilder& builder) {
        compute_output = builder.createBuffer(
            "compute_output", loom::BufferDesc{.size_bytes = 16});
        builder.readWrite(loom::ResourceHandle{compute_output});
        builder.setCallback(
            [&compute_material](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
                if (auto* compute = command_buffer.computeCommands()) {
                    compute->bindComputeMaterial(compute_material.view());
                    compute->dispatch(1, 1, 1);
                }
            });
    });
    renderer.graph().addPass("forward", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.submitItems();
    });

    auto bound = compute_material.get()->setStorage(0, compute_output);
    if (!bound) {
        std::fprintf(stderr, "setStorage failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        renderer.beginFrame();
        renderer.draw(mesh, material);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
