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

#ifndef LOOM_MERGED_GOLDEN_PBR_SHADER_DIR
#define LOOM_MERGED_GOLDEN_PBR_SHADER_DIR "shaders"
#endif

#ifndef LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR
#define LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR "shaders"
#endif

namespace {

enum class Scene {
    PostFx,
    Model,
    Pbr,
    Reflection,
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
    if (value == "pbr") {
        scene = Scene::Pbr;
        return true;
    }
    if (value == "reflection") {
        scene = Scene::Reflection;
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

    loom::MeshOwner pbr_mesh;
    loom::MaterialOwner pbr_material;
    loom::Camera pbr_camera;

    loom::MeshOwner reflection_ground;
    loom::MeshOwner reflection_cube;
    loom::MaterialOwner reflection_ground_material;
    loom::MaterialOwner reflection_cube_material;
    loom::Camera reflection_camera;
    loom::TextureOwner reflection_texture;
    loom::TextureOwner reflection_ground_texture;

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
    } else if (scene == Scene::Model) {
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
    } else if (scene == Scene::Pbr) {
        auto sphere = loom::geometry::makeSphere(
            loom::geometry::SphereOptions{
                .radius = 0.9f, .segments = 32, .rings = 16});
        if (!sphere) {
            return 1;
        }
        auto sphere_mesh = renderer.createMesh(std::move(*sphere));
        if (!sphere_mesh) {
            return 1;
        }
        pbr_mesh = std::move(*sphere_mesh);

        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                shaderPath(LOOM_MERGED_GOLDEN_PBR_SHADER_DIR, "pbr.vert.spv"),
            .fragment_shader = shaderPath(LOOM_MERGED_GOLDEN_PBR_SHADER_DIR,
                                          "pbr_direct.frag.spv"),
            .uniform_buffers =
                {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                 {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                 {3, static_cast<uint32_t>(sizeof(glm::vec4))},
                 {4, static_cast<uint32_t>(sizeof(glm::vec4))},
                 {5, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::Back,
        });
        if (!material) {
            return 1;
        }
        pbr_material = std::move(*material);

        pbr_camera.setPerspective(45.0f, 1.0f, 0.1f, 100.0f);
        pbr_camera.lookAt(glm::vec3(0.0f, 1.2f, 4.0f),
                          glm::vec3(0.0f, 0.9f, 0.0f),
                          glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.setCamera(&pbr_camera);

        const glm::vec4 base_metallic(0.18f, 0.42f, 0.95f, 0.0f);
        const glm::vec4 roughness(0.35f, 0.0f, 0.0f, 0.0f);
        const glm::vec4 camera_position(pbr_camera.position(), 1.0f);
        if (!loom::samples::setUniform(pbr_material, 3, base_metallic,
                                       "golden pbr") ||
            !loom::samples::setUniform(pbr_material, 4, roughness,
                                       "golden pbr") ||
            !loom::samples::setUniform(pbr_material, 5, camera_position,
                                       "golden pbr") ||
            !loom::samples::setUniform(pbr_material, 2,
                                       pbr_camera.viewProjection(),
                                       "golden pbr")) {
            return 1;
        }
    } else {
        auto ground = loom::geometry::makePlane(
            loom::geometry::PlaneOptions{
                .width = 24.0f,
                .depth = 24.0f,
                .with_normals = false,
                .with_texcoords = true});
        auto cube = loom::geometry::makeCube(
            loom::geometry::CubeOptions{.with_texcoords = false});
        if (!ground || !cube) {
            return 1;
        }
        auto ground_mesh = renderer.createMesh(std::move(*ground));
        auto cube_mesh = renderer.createMesh(std::move(*cube));
        if (!ground_mesh || !cube_mesh) {
            return 1;
        }
        reflection_ground = std::move(*ground_mesh);
        reflection_cube = std::move(*cube_mesh);

        const std::array<std::byte, 4> reflection_pixel = {
            std::byte{0x38}, std::byte{0x44}, std::byte{0x58},
            std::byte{0xFF}};
        const std::array<std::byte, 4> ground_pixel = {
            std::byte{0x90}, std::byte{0x90}, std::byte{0x90},
            std::byte{0xFF}};
        auto reflection = renderer.createTexture(
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = 1,
                              .height = 1},
            std::span<const std::byte>(reflection_pixel));
        auto ground_texture = renderer.createTexture(
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                              .width = 1,
                              .height = 1},
            std::span<const std::byte>(ground_pixel));
        if (!reflection || !ground_texture) {
            return 1;
        }
        reflection_texture = std::move(*reflection);
        reflection_ground_texture = std::move(*ground_texture);

        auto ground_material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shaderPath(
                LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR,
                "planar_ground.vert.spv"),
            .fragment_shader = shaderPath(
                LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR,
                "planar_ground.frag.spv"),
            .uniform_buffers =
                {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                 {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
            .image_views = {{0, 1, loom::SamplerDesc{}},
                            {7, 1, loom::SamplerDesc{}}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::None,
        });
        auto cube_material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shaderPath(
                LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR,
                "planar_scene.vert.spv"),
            .fragment_shader = shaderPath(
                LOOM_MERGED_GOLDEN_REFLECTION_SHADER_DIR,
                "planar_scene.frag.spv"),
            .uniform_buffers =
                {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                 {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                 {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .cull_mode = loom::CullMode::None,
        });
        if (!ground_material || !cube_material) {
            return 1;
        }
        reflection_ground_material = std::move(*ground_material);
        reflection_cube_material = std::move(*cube_material);

        (void)reflection_ground_material.get()->setTexture(
            0, reflection_texture.view());
        (void)reflection_ground_material.get()->setTexture(
            7, reflection_ground_texture.view());

        reflection_camera.setPerspective(45.0f, 1.0f, 0.1f, 100.0f);
        reflection_camera.lookAt(glm::vec3(0.0f, 4.2f, 10.0f),
                                 glm::vec3(0.0f, 1.0f, 0.0f),
                                 glm::vec3(0.0f, 1.0f, 0.0f));
        renderer.setCamera(&reflection_camera);

        const glm::vec4 tint(0.55f, 0.65f, 0.85f, 1.0f);
        if (!loom::samples::setUniform(reflection_ground_material, 2,
                                       reflection_camera.viewProjection(),
                                       "golden reflection") ||
            !loom::samples::setUniform(reflection_cube_material, 2,
                                       reflection_camera.viewProjection(),
                                       "golden reflection") ||
            !loom::samples::setUniform(reflection_cube_material, 3, tint,
                                       "golden reflection")) {
            return 1;
        }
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
                switch (scene) {
                    case Scene::PostFx:
                        gallery->draw(renderer, false, 0.0f);
                        break;
                    case Scene::Model:
                        renderer.draw(model_mesh.mesh, model_material,
                                      model_world);
                        break;
                    case Scene::Pbr:
                        renderer.draw(
                            pbr_mesh, pbr_material,
                            glm::translate(glm::mat4(1.0f),
                                           glm::vec3(0.0f, 0.9f, 0.0f)));
                        break;
                    case Scene::Reflection:
                        renderer.draw(reflection_ground,
                                      reflection_ground_material,
                                      glm::mat4(1.0f));
                        renderer.draw(reflection_cube,
                                      reflection_cube_material,
                                      glm::translate(glm::mat4(1.0f),
                                                     glm::vec3(0.0f, 0.7f,
                                                               0.0f)));
                        break;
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
