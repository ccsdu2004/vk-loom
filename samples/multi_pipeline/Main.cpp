#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom/policy/SubmitPolicy.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_MULTI_PIPELINE_SHADER_DIR
#define LOOM_MULTI_PIPELINE_SHADER_DIR "shaders"
#endif

namespace {

struct MultiPipelineScene {
    loom::Window&        window;
    loom::Renderer&      renderer;
    loom::Camera         camera;
    loom::MeshOwner      mesh;
    loom::MaterialOwner  solid_material;
    loom::MaterialOwner  flat_material;
    loom::MaterialOwner  transparent_material;
    loom::MaterialOwner  wire_material;

    MultiPipelineScene(loom::Window& window, loom::Renderer& renderer)
        : window(window), renderer(renderer) {}

    loom::MaterialOwner makeMaterial(const char* fragment_shader,
                                     const char* name, glm::vec4 color,
                                     loom::CullMode cull_mode,
                                     bool depth_write,
                                     loom::BlendMode blend_mode,
                                     loom::PolygonMode polygon_mode,
                                     float line_width) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_MULTI_PIPELINE_SHADER_DIR) + "/multi.vert.spv",
            .fragment_shader =
                std::string(LOOM_MULTI_PIPELINE_SHADER_DIR) + "/" +
                fragment_shader,
            .uniform_buffers = {{1,
                                 static_cast<uint32_t>(sizeof(glm::mat4))},
                                {2,
                                 static_cast<uint32_t>(sizeof(glm::mat4))},
                                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .depth_write = depth_write,
            .blend_mode = blend_mode,
            .cull_mode = cull_mode,
            .polygon_mode = polygon_mode,
            .line_width = line_width,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial (%s) failed: %s\n", name,
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        if (auto written = created->get()->setUniform(
                3, std::as_bytes(tint));
            !written) {
            std::fprintf(stderr, "setUniform (%s) failed: %s\n", name,
                         written.error().message.c_str());
            return loom::MaterialOwner{};
        }
        return std::move(*created);
    }

    bool initialize() {
        // Draw order is part of this sample: the transparent cube must come
        // last.
        auto submit_policy =
            renderer.setSubmitPolicy(loom::createImmediateSubmitPolicy());
        if (!submit_policy) {
            std::fprintf(stderr, "setSubmitPolicy failed: %s\n",
                         submit_policy.error().message.c_str());
            return false;
        }

        camera.setPerspective(
            45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
            100.0f);
        camera.lookAt(glm::vec3(0.0f, 1.4f, 7.0f),
                      glm::vec3(0.0f, 0.0f, 0.0f),
                      glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.setCamera(&camera);

        auto mesh_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
        if (!mesh_result) {
            std::fprintf(stderr, "createMesh failed: %s\n",
                         mesh_result.error().message.c_str());
            return false;
        }
        mesh = std::move(*mesh_result);

        solid_material = makeMaterial(
            "multi.frag.spv", "solid", glm::vec4(0.95f, 0.45f, 0.2f, 1.0f),
            loom::CullMode::Back, true, loom::BlendMode::Opaque,
            loom::PolygonMode::Fill, 1.0f);
        flat_material = makeMaterial(
            "flat.frag.spv", "flat", glm::vec4(1.0f), loom::CullMode::Back,
            true, loom::BlendMode::Opaque, loom::PolygonMode::Fill, 1.0f);
        transparent_material = makeMaterial(
            "multi.frag.spv", "transparent",
            glm::vec4(0.25f, 0.55f, 1.0f, 0.45f), loom::CullMode::None, false,
            loom::BlendMode::AlphaBlend, loom::PolygonMode::Fill, 1.0f);
        if (!solid_material || !flat_material || !transparent_material) {
            return false;
        }

        if (renderer.capabilities().fill_mode_non_solid) {
            const float line_width =
                renderer.capabilities().wide_lines ? 2.0f : 1.0f;
            wire_material = makeMaterial(
                "multi.frag.spv", "wire",
                glm::vec4(1.0f, 0.85f, 0.25f, 1.0f), loom::CullMode::None,
                false, loom::BlendMode::Opaque, loom::PolygonMode::Line,
                line_width);
            if (!wire_material) {
                return false;
            }
        } else {
            std::fprintf(
                stderr,
                "fillModeNonSolid unavailable; wireframe pipeline skipped\n");
        }
        return true;
    }

    bool renderFrame(const loom::FrameContext& context) {
        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        (void)solid_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        (void)flat_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        (void)transparent_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        if (wire_material) {
            (void)wire_material.get()->setUniform(
                2, std::as_bytes(view_projection_span));
        }

        const float time = context.frameParams().time_seconds;
        const glm::mat4 base = glm::rotate(
            glm::mat4(1.0f), time * 0.45f, glm::vec3(0.2f, 1.0f, 0.1f));

        const auto place = [](float x, float z) {
            return glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.0f, z));
        };

        const glm::mat4 solid_world =
            glm::scale(place(-2.2f, 0.0f) * base, glm::vec3(1.15f));
        const glm::mat4 flat_world =
            glm::scale(place(-0.7f, 0.0f) * base, glm::vec3(1.15f));

        // A solid backdrop makes the alpha pipeline easy to see.
        const glm::mat4 backdrop_world =
            glm::scale(place(2.2f, -1.1f) * base, glm::vec3(0.9f));
        const glm::mat4 transparent_world =
            glm::scale(place(2.2f, 0.2f) * base, glm::vec3(1.15f));

        renderer.draw(mesh, solid_material, solid_world);
        renderer.draw(mesh, flat_material, flat_world);
        if (wire_material) {
            const glm::mat4 wire_world =
                glm::scale(place(0.75f, 0.0f) * base, glm::vec3(1.15f));
            renderer.draw(mesh, wire_material, wire_world);
        }
        renderer.draw(mesh, solid_material, backdrop_world);
        renderer.draw(mesh, transparent_material, transparent_world);
        return true;
    }
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom multi_pipeline sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Multiple Pipelines",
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

    MultiPipelineScene scene{window, renderer};
    if (!scene.initialize()) {
        return 1;
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames, [&](const loom::FrameContext& context) {
            return scene.renderFrame(context);
        });
}
