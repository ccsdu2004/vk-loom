#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom/policy/SubmitPolicy.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include "../common/FrameLoop.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifndef LOOM_MODEL_VIEWER_SHADER_DIR
#define LOOM_MODEL_VIEWER_SHADER_DIR "shaders"
#endif

namespace {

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

std::filesystem::path sourceSamplesDir() {
    std::filesystem::path source = __FILE__;
    std::error_code error;
    if (source.is_relative()) {
        const std::filesystem::path absolute =
            std::filesystem::absolute(source, error);
        if (!error) {
            source = absolute;
        }
    }
    return source.parent_path().parent_path();
}

std::filesystem::path resolveAsset(const char* relative_path) {
    std::error_code error;
    std::vector<std::filesystem::path> roots;
    roots.push_back(sourceSamplesDir());

    const std::filesystem::path current = std::filesystem::current_path(error);
    if (!error) {
        roots.push_back(current / "samples");
        roots.push_back(current / ".." / "samples");
    }

    for (const std::filesystem::path& root : roots) {
        const std::filesystem::path candidate = root / relative_path;
        if (std::filesystem::exists(candidate, error) && !error) {
            return candidate;
        }
        error.clear();
    }
    return roots.front() / relative_path;
}

struct ModelPushConstants {
    glm::vec4 light_position{3.0f, 4.0f, 2.0f, 1.0f};
    glm::vec4 light_color{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec4 camera_position{0.0f, 0.0f, 3.0f, 1.0f};
    glm::vec4 base_color{0.72f, 0.75f, 0.82f, 1.0f};
};

struct ViewMesh {
    loom::MeshOwner mesh;
    glm::vec3 center{0.0f};
    float scale = 1.0f;
};

bool loadMesh(loom::Renderer& renderer, const std::string& path,
              bool import_texcoords, const char* label, ViewMesh& out) {
    loom::ObjImportOptions options;
    options.import_texcoords = import_texcoords;
    auto imported = loom::importObj(path, options);
    if (!imported) {
        std::fprintf(stderr, "importObj (%s) failed for '%s': %s\n", label,
                     path.c_str(), imported.error().message.c_str());
        return false;
    }

    loom::MeshData mesh_data = std::move(*imported);
    const loom::BoundingBox& bounds = mesh_data.local_bounds;
    out.center = (bounds.min + bounds.max) * 0.5f;
    const glm::vec3 extent = bounds.max - bounds.min;
    const float max_extent =
        std::max({extent.x, extent.y, extent.z, 0.0001f});
    out.scale = 1.6f / max_extent;

    auto created = renderer.createMesh(std::move(mesh_data));
    if (!created) {
        std::fprintf(stderr, "createMesh (%s) failed: %s\n", label,
                     created.error().message.c_str());
        return false;
    }
    out.mesh = std::move(*created);
    return true;
}

bool createMaterial(loom::Renderer& renderer, loom::MaterialDesc desc,
                    const char* label, loom::MaterialOwner& out) {
    auto created = renderer.createMaterial(std::move(desc));
    if (!created) {
        std::fprintf(stderr, "createMaterial (%s) failed: %s\n", label,
                     created.error().message.c_str());
        return false;
    }
    out = std::move(*created);
    return true;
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
        if (!loadMesh(renderer, primary_path, false, "model",
                      primary_mesh)) {
            return false;
        }

        ViewMesh textured;
        const std::string textured_path =
            model_path.empty() ? resolveAsset(kDefaultTexturedModel).string()
                               : model_path;
        if (!loadMesh(renderer, textured_path, true, "textured model",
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

        if (!createMaterial(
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

        if (!createMaterial(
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

        if (!createMaterial(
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

        if (!createMaterial(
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

        if (!createMaterial(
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
        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> span(&view_projection, 1);
        auto written =
            material.get()->setUniform(2, std::as_bytes(span));
        if (!written) {
            std::fprintf(stderr, "setUniform failed: %s\n",
                         written.error().message.c_str());
            return false;
        }
        return true;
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

        glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.5f,
            glm::vec3(0.0f, 1.0f, 0.0f));
        world = glm::scale(world, glm::vec3(active_mesh.scale));
        world = glm::translate(world, -active_mesh.center);

        switch (mode) {
            case Mode::Lit: {
                if (!setViewProjection(lit_material)) {
                    return false;
                }
                ModelPushConstants push_constants;
                push_constants.camera_position =
                    glm::vec4(camera.position(), 1.0f);
                const std::span<const ModelPushConstants> push_span(
                    &push_constants, 1);
                auto pushed = lit_material.get()->setPushConstants(
                    std::as_bytes(push_span));
                if (!pushed) {
                    std::fprintf(stderr, "setPushConstants failed: %s\n",
                                 pushed.error().message.c_str());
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
