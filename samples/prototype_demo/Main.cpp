#include <loom/Loom.h>
#include <loom_ext/prototype/Prototype.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

namespace {

namespace proto = loom::prototype;

proto::ShadingMode parseShading(const std::string& value,
                                proto::ShadingMode fallback) {
    if (value == "solid" || value == "solid_color") {
        return proto::ShadingMode::SolidColor;
    }
    if (value == "textured") {
        return proto::ShadingMode::Textured;
    }
    if (value == "pbr" || value == "simple_pbr") {
        return proto::ShadingMode::SimplePbr;
    }
    return fallback;
}

const char* shadingName(proto::ShadingMode mode) {
    switch (mode) {
        case proto::ShadingMode::SolidColor:
            return "solid";
        case proto::ShadingMode::Textured:
            return "textured";
        case proto::ShadingMode::SimplePbr:
            return "pbr";
    }
    return "unknown";
}

template <typename T>
bool setUniform(loom::MaterialOwner& material, std::uint32_t binding,
                const T& value) {
    return static_cast<bool>(material.get()->setUniform(
        binding, std::as_bytes(std::span<const T>(&value, 1))));
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
#ifdef LOOM_PROTOTYPE_DEMO_DEFAULT_MESH
    std::string mesh_path = LOOM_PROTOTYPE_DEMO_DEFAULT_MESH;
#else
    std::string mesh_path = "data/model/dragon.obj";
#endif
    std::string texture_path;
    std::string shading = "textured";

    CLI::App app{
        "Loom prototype_demo: PrototypeScene::loadFromFile + preset pipelines"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mesh", mesh_path, "Mesh file (OBJ / glTF / GLB)");
    app.add_option("--texture", texture_path, "Optional albedo texture path");
    app.add_option("--shading", shading, "solid | textured | pbr");
    CLI11_PARSE(app, argc, argv);

    const proto::ShadingMode mode =
        parseShading(shading, proto::ShadingMode::Textured);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Prototype",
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

    auto scene_result = proto::PrototypeScene::loadFromFile(
        renderer, mesh_path, texture_path, mode);
    if (!scene_result) {
        std::fprintf(stderr, "PrototypeScene::loadFromFile failed: %s\n",
                     scene_result.error().message.c_str());
        return 1;
    }
    auto scene = std::move(*scene_result);

    if (mode == proto::ShadingMode::SolidColor) {
        const glm::vec4 color(0.85f, 0.45f, 0.20f, 1.0f);
        if (!setUniform(scene.material, 3, color)) {
            std::fprintf(stderr, "setUniform(color) failed\n");
            return 1;
        }
    } else if (mode == proto::ShadingMode::SimplePbr) {
        const glm::vec4 params(0.25f, 0.45f, 0.0f, 0.0f);
        if (!setUniform(scene.material, 3, params)) {
            std::fprintf(stderr, "setUniform(pbr params) failed\n");
            return 1;
        }
    }

    const loom::BoundingBox bounds = scene.mesh.get()->localBounds();
    glm::vec3 center(0.0f);
    float radius = 1.0f;
    if (bounds.isValid()) {
        center = (bounds.min + bounds.max) * 0.5f;
        radius = std::max(glm::length(bounds.max - bounds.min) * 0.5f, 0.01f);
    }
    const float distance = radius * 2.6f + 1.0f;

    loom::Camera camera;
    renderer.setCamera(&camera);

    std::fprintf(stderr, "prototype_demo: shading=%s mesh=%s texture=%s\n",
                 shadingName(mode), mesh_path.c_str(),
                 texture_path.empty() ? "(none)" : texture_path.c_str());

    renderer.graph().clear();
    renderer.graph().addPass("prototype", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                const loom::Mesh& mesh = *scene.mesh.get();
                command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                command_buffer.bindIndexBuffer(mesh.indexBuffer());
                command_buffer.bindMaterial(scene.material.view(),
                                            mesh.vertexLayout());
                command_buffer.drawIndexed(
                    static_cast<std::uint32_t>(mesh.indexCount()));
            });
    });

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            const float time = context.frameParams().time_seconds;
            const float aspect =
                static_cast<float>(window.width()) /
                static_cast<float>(window.height());

            const float orbit = time * 0.25f;
            camera.setPerspective(45.0f, aspect, radius * 0.01f,
                                  distance * 4.0f + radius * 4.0f);
            camera.lookAt(center + glm::vec3(std::sin(orbit) * distance,
                                             radius * 0.4f,
                                             std::cos(orbit) * distance),
                          center, glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 to_origin = glm::translate(glm::mat4(1.0f), -center);
            const glm::mat4 spin =
                glm::rotate(glm::mat4(1.0f), time * 0.5f, glm::vec3(0, 1, 0));
            const glm::mat4 to_center = glm::translate(glm::mat4(1.0f), center);
            const glm::mat4 world = to_center * spin * to_origin;

            if (!scene.setViewProjection(camera.viewProjection())) {
                return false;
            }
            if (!scene.setWorld(world)) {
                return false;
            }
            return true;
        });
}
