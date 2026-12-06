#include <loom/Loom.h>
#include <loom/import/Import.h>
#include <loom_ext/prototype/Prototype.h>

#include <CLI/CLI.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <thread>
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

// CPU-side import result produced on a worker thread and consumed on the main
// thread once `ready` is set.
struct LoadResult {
    bool         ok = false;
    bool         has_texture = false;
    std::string  error;
    loom::MeshData mesh;
    loom::TextureImage texture;
};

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
        "Loom prototype_demo: async load + preset pipelines"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mesh", mesh_path, "Mesh file (OBJ / glTF / GLB)");
    app.add_option("--texture", texture_path, "Optional albedo texture path");
    app.add_option("--shading", shading, "solid | textured | pbr");
    CLI11_PARSE(app, argc, argv);

    const proto::ShadingMode mode =
        parseShading(shading, proto::ShadingMode::Textured);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Prototype (async load)",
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
    renderer.setCamera(&camera);

    // Parse assets off the main thread so the window appears immediately.
    LoadResult load;
    std::atomic<bool> ready{false};
    std::thread worker([&]() {
        loom::MeshImportOptions mesh_options;
        mesh_options.import_texcoords = mode != proto::ShadingMode::SolidColor;
        auto mesh = loom::importMesh(mesh_path, mesh_options);
        if (!mesh) {
            load.error = mesh.error().message;
            ready.store(true, std::memory_order_release);
            return;
        }
        load.mesh = std::move(*mesh);
        if (!texture_path.empty()) {
            auto texture = loom::importTexture(texture_path);
            if (!texture) {
                load.error = texture.error().message;
                ready.store(true, std::memory_order_release);
                return;
            }
            load.texture = std::move(*texture);
            load.has_texture = true;
        }
        load.ok = true;
        ready.store(true, std::memory_order_release);
    });

    loom::MeshOwner scene_mesh;
    loom::MaterialOwner scene_material;
    loom::TextureOwner scene_texture;
    bool scene_ready = false;
    glm::vec3 center(0.0f);
    float radius = 1.0f;

    // While loading, clear the swapchain.
    renderer.graph().clear();
    renderer.graph().addPass("loading", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [](loom::CommandBuffer&, const loom::FrameParams&) {});
    });

    const auto build_scene = [&]() -> bool {
        auto mesh = renderer.createMesh(std::move(load.mesh));
        if (!mesh) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh.error().message.c_str());
            return false;
        }
        scene_mesh = std::move(*mesh);

        proto::PrototypePipelineBuilder builder(renderer);
        builder.shading(mode).cull(loom::CullMode::Back);
        auto material = builder.build();
        if (!material) {
            std::fprintf(stderr, "build material failed: %s\n",
                         material.error().message.c_str());
            return false;
        }
        scene_material = std::move(*material);
        renderer.warmupPipeline(scene_material.view(),
                                scene_mesh.get()->vertexLayout());

        if (mode != proto::ShadingMode::SolidColor) {
            if (load.has_texture) {
                auto texture = renderer.createTexture(load.texture.desc,
                                                      load.texture.pixels);
                if (!texture) {
                    std::fprintf(stderr, "createTexture failed: %s\n",
                                 texture.error().message.c_str());
                    return false;
                }
                scene_texture = std::move(*texture);
            } else {
                const std::byte white[4] = {std::byte{0xFF}, std::byte{0xFF},
                                            std::byte{0xFF}, std::byte{0xFF}};
                loom::TextureDesc desc;
                desc.format = loom::TextureFormat::RGBA8_SRGB;
                desc.width = 1;
                desc.height = 1;
                auto texture = renderer.createTexture(
                    desc, std::span<const std::byte>(white, 4));
                if (!texture) {
                    std::fprintf(stderr, "fallback texture failed: %s\n",
                                 texture.error().message.c_str());
                    return false;
                }
                scene_texture = std::move(*texture);
            }
            (void)scene_material.get()->setTexture(0, scene_texture.view());
        }

        if (mode == proto::ShadingMode::SolidColor) {
            (void)setUniform(scene_material, 3,
                             glm::vec4(0.85f, 0.45f, 0.20f, 1.0f));
        } else if (mode == proto::ShadingMode::SimplePbr) {
            (void)setUniform(scene_material, 3,
                             glm::vec4(0.25f, 0.45f, 0.0f, 0.0f));
        }

        const loom::BoundingBox bounds = scene_mesh.get()->localBounds();
        if (bounds.isValid()) {
            center = (bounds.min + bounds.max) * 0.5f;
            radius = std::max(glm::length(bounds.max - bounds.min) * 0.5f, 0.01f);
        }
        renderer.graph().clear();
        renderer.graph().addPass(
            "prototype", [&](loom::PassBuilder& pass_builder) {
                const loom::TextureHandle depth =
                    pass_builder.createDepth("depth", loom::DepthDesc{});
                pass_builder.write(loom::ResourceHandle{depth});
                pass_builder.writeSwapchain();
                pass_builder.setCallback(
                    [&](loom::CommandBuffer& command_buffer,
                        const loom::FrameParams&) {
                        const loom::Mesh& mesh = *scene_mesh.get();
                        command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                        command_buffer.bindIndexBuffer(mesh.indexBuffer());
                        command_buffer.bindMaterial(scene_material.view(),
                                                    mesh.vertexLayout());
                        command_buffer.drawIndexed(
                            static_cast<std::uint32_t>(mesh.indexCount()));
                    });
            });
        return true;
    };

    std::fprintf(stderr, "prototype_demo: loading %s (shading=%s)\n",
                 mesh_path.c_str(), shadingName(mode));

    bool failed = false;
    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();

        if (!scene_ready && ready.load(std::memory_order_acquire)) {
            if (!load.ok) {
                std::fprintf(stderr, "asset load failed: %s\n",
                             load.error.c_str());
                failed = true;
                break;
            }
            if (!build_scene()) {
                failed = true;
                break;
            }
            scene_ready = true;
            worker.join();
        }

        const loom::FrameContext context = renderer.beginFrame();
        if (!context) {
            continue;
        }

        if (scene_ready) {
            const float time = context.frameParams().time_seconds;
            const float aspect =
                static_cast<float>(window.width()) /
                static_cast<float>(window.height());
            const float distance = radius * 2.6f + 1.0f;
            const float orbit = time * 0.25f;
            camera.setPerspective(45.0f, aspect, radius * 0.01f,
                                  distance * 4.0f + radius * 4.0f);
            camera.lookAt(center + glm::vec3(std::sin(orbit) * distance,
                                             radius * 0.4f,
                                             std::cos(orbit) * distance),
                          center, glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 to_origin =
                glm::translate(glm::mat4(1.0f), -center);
            const glm::mat4 spin = glm::rotate(
                glm::mat4(1.0f), time * 0.5f, glm::vec3(0, 1, 0));
            const glm::mat4 to_center =
                glm::translate(glm::mat4(1.0f), center);
            const glm::mat4 world = to_center * spin * to_origin;

            (void)setUniform(scene_material, 2, camera.viewProjection());
            (void)setUniform(scene_material, 1, world);
        }

        renderer.endFrame();
        ++rendered;
    }

    if (worker.joinable()) {
        worker.join();
    }
    return failed ? 1 : 0;
}
