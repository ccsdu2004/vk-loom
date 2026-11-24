#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include "common/ModelScene.h"
#include "common/SceneGallery.h"

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_MERGED_GOLDEN_POSTFX_SHADER_DIR
#define LOOM_MERGED_GOLDEN_POSTFX_SHADER_DIR "shaders"
#endif

#ifndef LOOM_MERGED_GOLDEN_MODEL_SHADER_DIR
#define LOOM_MERGED_GOLDEN_MODEL_SHADER_DIR "shaders"
#endif

#ifndef LOOM_MERGED_GOLDEN_MODEL_ASSET
#define LOOM_MERGED_GOLDEN_MODEL_ASSET "model.obj"
#endif

namespace {

enum class Scene {
    PostFx,
    Model,
};

bool parseScene(const std::string& value, Scene& scene) {
    if (value == "postfx") {
        scene = Scene::PostFx;
        return true;
    }
    if (value == "model") {
        scene = Scene::Model;
        return true;
    }
    return false;
}

std::string shaderPath(const char* dir, const char* name) {
    return std::string(dir) + "/" + name;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 1;
    uint32_t size = 64;
    std::string output;
    std::string scene_name = "postfx";

    CLI::App app{"Loom merged sample golden scene"};
    app.add_option("--frames", frames, "Frames to render");
    app.add_option("--size", size, "Square render size");
    app.add_option("--output", output, "PPM output path");
    app.add_option("--scene", scene_name, "Scene: postfx or model");
    CLI11_PARSE(app, argc, argv);

    Scene scene = Scene::PostFx;
    if (!parseScene(scene_name, scene)) {
        std::fprintf(stderr, "unknown scene '%s'; using postfx\n",
                     scene_name.c_str());
        scene = Scene::PostFx;
    }

    auto renderer_result =
        loom::Renderer::createHeadless(size, size, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::createHeadless failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    std::unique_ptr<loom::samples::SceneGallery> gallery;
    loom::TextureOwner postfx_texture;
    loom::samples::ViewMesh model_mesh;
    loom::MaterialOwner model_material;
    loom::Camera model_camera;
    glm::mat4 model_world{1.0f};

    if (scene == Scene::PostFx) {
        const std::array<std::byte, 4> white = {
            std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF},
            std::byte{0xFF}};
        auto texture = renderer.createTexture(
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 1,
                              .height = 1},
            std::span<const std::byte>(white));
        if (!texture) {
            std::fprintf(stderr, "createTexture failed: %s\n",
                         texture.error().message.c_str());
            return 1;
        }
        postfx_texture = std::move(*texture);

        gallery = std::make_unique<loom::samples::SceneGallery>(
            renderer, [](const char* name) {
                return shaderPath(LOOM_MERGED_GOLDEN_POSTFX_SHADER_DIR, name);
            });
        if (!gallery->initialize(postfx_texture.view(), size, size)) {
            return 1;
        }
        gallery->update(0.0f, size, size, false);
    } else {
        if (!loom::samples::loadObjViewMesh(
                renderer, LOOM_MERGED_GOLDEN_MODEL_ASSET, false,
                "golden model", model_mesh)) {
            return 1;
        }
        if (!loom::samples::createModelMaterial(
                renderer,
                loom::MaterialDesc{
                    .vertex_shader =
                        shaderPath(LOOM_MERGED_GOLDEN_MODEL_SHADER_DIR,
                                   "lit.vert.spv"),
                    .fragment_shader =
                        shaderPath(LOOM_MERGED_GOLDEN_MODEL_SHADER_DIR,
                                   "lit.frag.spv"),
                    .uniform_buffers =
                        {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                         {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
                    .push_constants =
                        {{0, static_cast<uint32_t>(
                                 sizeof(loom::samples::ModelPushConstants))}},
                    .requires_depth = true,
                    .cull_mode = loom::CullMode::None,
                },
                "golden model", model_material)) {
            return 1;
        }

        model_camera.setPerspective(50.0f, 1.0f, 0.1f, 100.0f);
        model_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                            glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.setCamera(&model_camera);

        loom::samples::ModelPushConstants push_constants;
        push_constants.camera_position =
            glm::vec4(model_camera.position(), 1.0f);
        if (!loom::samples::setPushConstants(model_material, push_constants,
                                             "golden model") ||
            !loom::samples::setUniform(model_material, 2,
                                       model_camera.viewProjection(),
                                       "golden model")) {
            return 1;
        }
        model_world = loom::samples::modelWorldTransform(model_mesh, 0.0f);
    }

    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "offscreen",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = size,
                              .height = size});
        const auto depth = builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{offscreen});
        builder.write(loom::ResourceHandle{depth});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (scene == Scene::PostFx) {
                    gallery->draw(renderer, false, 0.0f);
                } else {
                    renderer.draw(model_mesh.mesh, model_material,
                                  model_world);
                }
            });
    });
    renderer.graph().addPass("readback", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle target = builder.createTexture(
            "readback_target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = 1,
                              .height = 1});
        builder.read(loom::ResourceHandle{offscreen});
        builder.write(loom::ResourceHandle{target});
        builder.setCallback(
            [](loom::CommandBuffer&, const loom::FrameParams&) {});
    });

    const int render_count = frames > 0 ? frames : 1;
    for (int frame = 0; frame < render_count; ++frame) {
        renderer.beginFrame();
        renderer.endFrame();
    }
    loom::detail::rendererWaitIdle(renderer);

    if (!output.empty()) {
        if (auto saved = renderer.saveTexture(offscreen, output); !saved) {
            std::fprintf(stderr, "saveTexture failed: %s\n",
                         saved.error().message.c_str());
            return 1;
        }
    }
    std::printf("merged_scene_golden: %s %ux%u\n", scene_name.c_str(), size,
                size);
    return 0;
}
