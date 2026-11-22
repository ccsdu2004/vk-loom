#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/policy/SubmitPolicy.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"
#include "../common/ModelScene.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_MODEL_VIEWER_SHADER_DIR
#define LOOM_MODEL_VIEWER_SHADER_DIR "shaders"
#endif

namespace {

using loom::samples::ModelPushConstants;
using loom::samples::ViewMesh;
using loom::samples::createModelMaterial;
using loom::samples::loadObjViewMesh;
using loom::samples::modelWorldTransform;
using loom::samples::resolveAsset;
using loom::samples::setPushConstants;
using loom::samples::setUniform;

constexpr const char* kDefaultLitModel = "model_viewer/assets/dragon.obj";
constexpr const char* kDefaultTexturedModel =
    "model_viewer/assets/quad_uv.obj";
constexpr const char* kDefaultTexture = "model_viewer/assets/checker.ppm";

enum class Mode {
    Lit,
    Toon,
    Outline,
    Textured,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Lit:
            return "lit";
        case Mode::Toon:
            return "toon";
        case Mode::Outline:
            return "outline";
        case Mode::Textured:
            return "textured";
    }
    return "lit";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "lit") {
        mode = Mode::Lit;
        return true;
    }
    if (value == "toon") {
        mode = Mode::Toon;
        return true;
    }
    if (value == "outline") {
        mode = Mode::Outline;
        return true;
    }
    if (value == "textured") {
        mode = Mode::Textured;
        return true;
    }
    return false;
}

std::string shader(const char* name) {
    return std::string(LOOM_MODEL_VIEWER_SHADER_DIR) + "/" + name;
}

struct ModelViewer {
    loom::Window& window;
    loom::Renderer& renderer;
    loom::Camera camera;
    Mode mode = Mode::Lit;

    ViewMesh primary_mesh;
    ViewMesh textured_mesh;

    loom::MaterialOwner lit_material;
    loom::MaterialOwner toon_material;
    loom::MaterialOwner outline_material;
    loom::MaterialOwner outline_body_material;
    loom::MaterialOwner textured_material;
    loom::TextureOwner texture;

    ModelViewer(loom::Window& window, loom::Renderer& renderer)
        : window(window), renderer(renderer) {}

    bool initialize(const std::string& model_path,
                    const std::string& texture_path) {
        const std::string primary_path =
            model_path.empty() ? resolveAsset(kDefaultLitModel).string()
                               : model_path;
        if (!loadObjViewMesh(renderer, primary_path, false, "model",
                             primary_mesh)) {
            return false;
        }

        ViewMesh textured;
        const std::string textured_path =
            model_path.empty() ? resolveAsset(kDefaultTexturedModel).string()
                               : model_path;
        if (!loadObjViewMesh(renderer, textured_path, true, "textured model",
                             textured)) {
            return false;
        }
        textured_mesh = std::move(textured);

        auto submit_policy =
            renderer.setSubmitPolicy(loom::createImmediateSubmitPolicy());
        if (!submit_policy) {
            std::fprintf(stderr, "setSubmitPolicy failed: %s\n",
                         submit_policy.error().message.c_str());
            return false;
        }

        camera.setPerspective(
            50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
            100.0f);
        camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                      glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.setCamera(&camera);

        if (!createModelMaterial(
                renderer,
                loom::MaterialDesc{
                    .vertex_shader = shader("lit.vert.spv"),
                    .fragment_shader = shader("lit.frag.spv"),
                    .uniform_buffers =
                        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                         {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
                    .push_constants =
                        {{0, static_cast<uint32_t>(
                                 sizeof(ModelPushConstants))}},
                    .requires_depth = true,
                    .cull_mode = loom::CullMode::None,
                },
                "lit", lit_material)) {
            return false;
        }

        if (!createModelMaterial(
                renderer,
                loom::MaterialDesc{
                    .vertex_shader = shader("toon.vert.spv"),
                    .fragment_shader = shader("toon.frag.spv"),
                    .uniform_buffers =
                        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                         {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
                    .requires_depth = true,
                    .cull_mode = loom::CullMode::None,
                },
                "toon", toon_material)) {
            return false;
        }

        if (!createModelMaterial(
                renderer,
                loom::MaterialDesc{
                    .vertex_shader = shader("outline.vert.spv"),
                    .fragment_shader = shader("outline.frag.spv"),
                    .uniform_buffers =
                        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                         {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
                    .requires_depth = true,
                    .cull_mode = loom::CullMode::Front,
                },
                "outline", outline_material)) {
            return false;
        }

        if (!createModelMaterial(
                renderer,
                loom::MaterialDesc{
                    .vertex_shader = shader("outline_body.vert.spv"),
                    .fragment_shader = shader("outline_body.frag.spv"),
                    .uniform_buffers =
                        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                         {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
                    .requires_depth = true,
                    .cull_mode = loom::CullMode::None,
                },
                "outline body", outline_body_material)) {
            return false;
        }

        const std::string resolved_texture_path =
            texture_path.empty() ? resolveAsset(kDefaultTexture).string()
                                 : texture_path;
        auto imported_texture = loom::importTexture(resolved_texture_path);
        if (!imported_texture) {
            std::fprintf(stderr, "importTexture failed for '%s': %s\n",
                         resolved_texture_path.c_str(),
                         imported_texture.error().message.c_str());
            return false;
        }

        loom::TextureDesc texture_desc = imported_texture->desc;
        texture_desc.mip_levels = std::max(
            1u, static_cast<uint32_t>(std::bit_width(std::max(
                    imported_texture->desc.width,
                    imported_texture->desc.height))));
        auto created_texture = renderer.createTexture(
            texture_desc,
            std::span<const std::byte>(imported_texture->pixels));
        if (!created_texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         created_texture.error().message.c_str());
            return false;
        }
        texture = std::move(*created_texture);

        if (!createModelMaterial(
                renderer,
                loom::MaterialDesc{
                    .vertex_shader = shader("textured.vert.spv"),
                    .fragment_shader = shader("textured.frag.spv"),
                    .uniform_buffers =
                        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                         {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
                    .image_views = {{0}},
                    .requires_depth = true,
                    .cull_mode = loom::CullMode::None,
                },
                "textured", textured_material)) {
            return false;
        }

        auto bound = textured_material.get()->setTexture(0, texture.view());
        if (!bound) {
            std::fprintf(stderr, "setTexture failed: %s\n",
                         bound.error().message.c_str());
            return false;
        }

        return true;
    }

    void selectMode(Mode next) {
        if (mode == next) {
            return;
        }
        mode = next;
        std::printf("mode: %s\n", modeName(mode));
    }

    bool setViewProjection(loom::MaterialOwner& material) {
        return setUniform(material, 2, camera.viewProjection());
    }

    bool renderFrame(const loom::FrameContext& context) {
        if (window.keyState(loom::Key::Num1).pressed) {
            selectMode(Mode::Lit);
        }
        if (window.keyState(loom::Key::Num2).pressed) {
            selectMode(Mode::Toon);
        }
        if (window.keyState(loom::Key::Num3).pressed) {
            selectMode(Mode::Outline);
        }
        if (window.keyState(loom::Key::Num4).pressed) {
            selectMode(Mode::Textured);
        }

        const ViewMesh& active_mesh =
            mode == Mode::Textured ? textured_mesh : primary_mesh;

        const glm::mat4 world =
            modelWorldTransform(active_mesh,
                                context.frameParams().time_seconds * 0.5f);

        switch (mode) {
            case Mode::Lit: {
                if (!setViewProjection(lit_material)) {
                    return false;
                }
                ModelPushConstants push_constants;
                push_constants.camera_position =
                    glm::vec4(camera.position(), 1.0f);
                if (!setPushConstants(lit_material, push_constants)) {
                    return false;
                }
                renderer.draw(active_mesh.mesh, lit_material, world);
                break;
            }
            case Mode::Toon:
                if (!setViewProjection(toon_material)) {
                    return false;
                }
                renderer.draw(active_mesh.mesh, toon_material, world);
                break;
            case Mode::Outline:
                if (!setViewProjection(outline_material) ||
                    !setViewProjection(outline_body_material)) {
                    return false;
                }
                renderer.draw(active_mesh.mesh, outline_material, world);
                renderer.draw(active_mesh.mesh, outline_body_material, world);
                break;
            case Mode::Textured:
                if (!setViewProjection(textured_material)) {
                    return false;
                }
                renderer.draw(active_mesh.mesh, textured_material, world);
                break;
        }

        return true;
    }
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string model_path;
    std::string texture_path;
    std::string initial_mode = "lit";

    CLI::App app{"Loom model_viewer sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", initial_mode,
                   "Initial mode: lit, toon, outline, textured");
    app.add_option("--model", model_path,
                   "Path to an OBJ model (defaults to the bundled dragon)");
    app.add_option("--texture", texture_path,
                   "Image file used by textured mode");
    CLI11_PARSE(app, argc, argv);

    Mode mode = Mode::Lit;
    if (!parseMode(initial_mode, mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using lit\n",
                     initial_mode.c_str());
        mode = Mode::Lit;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Model Viewer",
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

    ModelViewer viewer{window, renderer};
    viewer.mode = mode;
    if (!viewer.initialize(model_path, texture_path)) {
        return 1;
    }

    std::printf("mode: %s (1=lit, 2=toon, 3=outline, 4=textured)\n",
                modeName(viewer.mode));

    return loom::samples::runFrameLoop(
        window, renderer, frames, [&](const loom::FrameContext& context) {
            return viewer.renderFrame(context);
        });
}
