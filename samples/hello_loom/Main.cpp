#include <loom/Loom.h>
#include <loom/builtin/Meshes.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#ifndef LOOM_HELLO_SHADER_DIR
#define LOOM_HELLO_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = std::atoi(argv[++i]);
        }
    }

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
        renderer.createMesh(loom::builtin::meshes::triangle());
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
