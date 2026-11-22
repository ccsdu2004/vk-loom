#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "../common/PostProcess.h"

#ifndef LOOM_TEXTURE_DEMO_SHADER_DIR
#define LOOM_TEXTURE_DEMO_SHADER_DIR "shaders"
#endif

namespace {

enum class Mode : uint32_t {
    Basic = 0,
    Custom = 1,
    Array = 2,
    Ops = 3,
};

constexpr std::array<const char*, 4> kModeNames = {
    "basic",
    "custom",
    "array",
    "ops",
};

const char* modeName(Mode mode) {
    return kModeNames[static_cast<size_t>(mode)];
}

std::optional<Mode> parseMode(const std::string& name) {
    for (size_t i = 0; i < kModeNames.size(); ++i) {
        if (name == kModeNames[i]) {
            return static_cast<Mode>(i);
        }
    }
    return std::nullopt;
}

struct SampleOptions {
    int frames = 0;
    std::string texture;
    std::string ground_texture;
};

struct ModeResources {
    loom::MeshOwner mesh;
    loom::MaterialOwner material;
    loom::TextureOwner texture;
    bool ready = false;
};

std::string defaultTextureFor(Mode mode) {
    switch (mode) {
        case Mode::Basic:
            return std::string(LOOM_DATA_DIR) + "/images/cat.png";
        case Mode::Custom:
        case Mode::Ops:
            return std::string(LOOM_DATA_DIR) + "/images/kitten.png";
        case Mode::Array:
            return std::string(LOOM_DATA_DIR) +
                   "/images/texturearray_rocks_rgba.ktx";
    }
    return std::string(LOOM_DATA_DIR) + "/images/cat.png";
}

std::string texturePathFor(Mode mode, const SampleOptions& options) {
    if (!options.texture.empty()) {
        return options.texture;
    }
    return defaultTextureFor(mode);
}

std::string groundTexturePath(const SampleOptions& options) {
    if (!options.ground_texture.empty()) {
        return options.ground_texture;
    }
    return std::string(LOOM_DATA_DIR) + "/images/wall.png";
}

loom::Expected<loom::TextureOwner, loom::Error> loadMippedTexture(
    loom::Renderer& renderer, const std::string& path,
    uint32_t* out_mip_levels = nullptr) {
    auto imported = loom::importTexture(path);
    if (!imported) {
        return imported.error().toError();
    }
    loom::TextureDesc desc = imported->desc;
    desc.mip_levels = std::max(
        1u, static_cast<uint32_t>(std::bit_width(
                std::max(desc.width, desc.height))));
    auto texture = renderer.createTexture(
        desc, std::span<const std::byte>(imported->pixels));
    if (!texture) {
        return texture.error();
    }
    if (out_mip_levels != nullptr) {
        *out_mip_levels = desc.mip_levels;
    }
    return std::move(*texture);
}

loom::Expected<loom::MeshOwner, loom::Error> createQuadMesh(
    loom::Renderer& renderer, const std::array<glm::vec3, 4>& positions,
    const std::array<glm::vec2, 4>& texcoords) {
    loom::MeshData quad = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions.data(), positions.size()),
        std::span<const glm::vec2>(texcoords.data(), texcoords.size()));
    quad.indices = {0, 1, 2, 0, 2, 3};
    if (!quad.validate()) {
        return loom::Error{loom::Error::Code::InvalidMeshLayout,
                           "quad mesh validation failed"};
    }
    auto mesh = renderer.createMesh(std::move(quad));
    if (!mesh) {
        return mesh.error();
    }
    return std::move(*mesh);
}

bool setupBasic(loom::Renderer& renderer, const SampleOptions& options,
                ModeResources& target) {
    const std::string path = texturePathFor(Mode::Basic, options);
    auto texture = loadMippedTexture(renderer, path);
    if (!texture) {
        std::fprintf(stderr, "load texture failed (%s): %s\n", path.c_str(),
                     texture.error().message.c_str());
        return false;
    }

    const std::array<glm::vec3, 4> positions = {
        glm::vec3{-0.5f, -0.5f, 0.0f},
        glm::vec3{0.5f, -0.5f, 0.0f},
        glm::vec3{0.5f, 0.5f, 0.0f},
        glm::vec3{-0.5f, 0.5f, 0.0f},
    };
    const std::array<glm::vec2, 4> texcoords = {
        glm::vec2{0.0f, 0.0f},
        glm::vec2{1.0f, 0.0f},
        glm::vec2{1.0f, 1.0f},
        glm::vec2{0.0f, 1.0f},
    };
    auto mesh = createQuadMesh(renderer, positions, texcoords);
    if (!mesh) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh.error().message.c_str());
        return false;
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/quad.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/quad.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material.error().message.c_str());
        return false;
    }

    if (auto bound = material->get()->setTexture(0, texture->view());
        !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return false;
    }

    target.texture = std::move(*texture);
    target.mesh = std::move(*mesh);
    target.material = std::move(*material);
    return true;
}

bool setupCustom(loom::Renderer& renderer, const SampleOptions& options,
                 ModeResources& target) {
    const std::string path = texturePathFor(Mode::Custom, options);
    uint32_t mip_levels = 1;
    auto texture = loadMippedTexture(renderer, path, &mip_levels);
    if (!texture) {
        std::fprintf(stderr, "load texture failed (%s): %s\n", path.c_str(),
                     texture.error().message.c_str());
        return false;
    }

    const std::array<glm::vec3, 4> positions = {
        glm::vec3{-0.85f, -0.85f, 0.0f},
        glm::vec3{0.85f, -0.85f, 0.0f},
        glm::vec3{0.85f, 0.85f, 0.0f},
        glm::vec3{-0.85f, 0.85f, 0.0f},
    };
    const std::array<glm::vec2, 4> texcoords = {
        glm::vec2{0.0f, 0.0f},
        glm::vec2{3.0f, 0.0f},
        glm::vec2{3.0f, 3.0f},
        glm::vec2{0.0f, 3.0f},
    };
    auto mesh = createQuadMesh(renderer, positions, texcoords);
    if (!mesh) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh.error().message.c_str());
        return false;
    }

    loom::SamplerDesc sampler;
    sampler.mag_filter = loom::FilterMode::Nearest;
    sampler.min_filter = loom::FilterMode::Nearest;
    sampler.mipmap_mode = loom::MipmapMode::Nearest;
    sampler.address_u = loom::AddressMode::ClampToEdge;
    sampler.address_v = loom::AddressMode::ClampToEdge;
    sampler.max_lod =
        static_cast<float>(std::max(1u, mip_levels) - 1);
    if (renderer.capabilities().sampler_anisotropy) {
        sampler.anisotropy_enable = true;
        sampler.max_anisotropy = 8;
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/sampler.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/sampler.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0, 1, sampler}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material.error().message.c_str());
        return false;
    }

    if (auto bound = material->get()->setTexture(0, texture->view());
        !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return false;
    }

    target.texture = std::move(*texture);
    target.mesh = std::move(*mesh);
    target.material = std::move(*material);
    return true;
}

bool setupArray(loom::Renderer& renderer, const SampleOptions& options,
                ModeResources& target) {
    const std::string path = texturePathFor(Mode::Array, options);
    auto imported = loom::importTexture(path);
    if (!imported) {
        std::fprintf(stderr, "importTexture failed (%s): %s\n", path.c_str(),
                     imported.error().message.c_str());
        return false;
    }

    auto texture = renderer.createTexture(
        imported->desc, std::span<const std::byte>(imported->pixels));
    if (!texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture.error().message.c_str());
        return false;
    }

    const std::array<glm::vec3, 4> positions = {
        glm::vec3{-0.9f, -0.65f, 0.0f},
        glm::vec3{0.9f, -0.65f, 0.0f},
        glm::vec3{0.9f, 0.65f, 0.0f},
        glm::vec3{-0.9f, 0.65f, 0.0f},
    };
    const std::array<glm::vec2, 4> texcoords = {
        glm::vec2{0.0f, 0.0f},
        glm::vec2{1.0f, 0.0f},
        glm::vec2{1.0f, 1.0f},
        glm::vec2{0.0f, 1.0f},
    };
    auto mesh = createQuadMesh(renderer, positions, texcoords);
    if (!mesh) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh.error().message.c_str());
        return false;
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/array.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/array.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material.error().message.c_str());
        return false;
    }

    if (auto bound = material->get()->setTexture(0, texture->view());
        !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return false;
    }

    const float layer_count =
        static_cast<float>(std::max(1u, imported->desc.array_layers));
    const float columns = std::ceil(std::sqrt(layer_count));
    const float rows = std::ceil(layer_count / columns);
    const glm::vec4 layer_params(layer_count, columns, rows, 0.0f);
    const std::span<const glm::vec4> layer_span(&layer_params, 1);
    if (auto written =
            material->get()->setUniform(3, std::as_bytes(layer_span));
        !written) {
        std::fprintf(stderr, "setUniform (layers) failed: %s\n",
                     written.error().message.c_str());
        return false;
    }

    target.texture = std::move(*texture);
    target.mesh = std::move(*mesh);
    target.material = std::move(*material);
    return true;
}

bool setupOps(loom::Renderer& renderer, const SampleOptions& options,
              ModeResources& target) {
    const std::string source_path = texturePathFor(Mode::Ops, options);
    auto source = loom::samples::loadTexture(renderer, source_path);
    if (!source) {
        std::fprintf(stderr, "loadTexture failed (%s): %s\n",
                     source_path.c_str(),
                     source.error().message.c_str());
        return false;
    }

    const std::string wall_path = groundTexturePath(options);
    auto wall = loom::samples::loadTexture(renderer, wall_path);
    if (!wall) {
        std::fprintf(stderr, "loadTexture (wall) failed (%s): %s\n",
                     wall_path.c_str(), wall.error().message.c_str());
        return false;
    }

    auto cleared = renderer.copyTexture(wall->view());
    if (!cleared) {
        std::fprintf(stderr, "copyTexture failed: %s\n",
                     cleared.error().message.c_str());
        return false;
    }
    if (auto result = renderer.clearTexture(
            cleared->view(), glm::vec4(1.0f, 0.2f, 0.1f, 1.0f));
        !result) {
        std::fprintf(stderr, "clearTexture failed: %s\n",
                     result.error().message.c_str());
        return false;
    }

    auto pixels = renderer.readTexture(cleared->view());
    if (!pixels) {
        std::fprintf(stderr, "readTexture failed: %s\n",
                     pixels.error().message.c_str());
        return false;
    }
    std::printf("read back %zu bytes after clear\n", pixels->size());

    auto copy = renderer.copyTexture(source->view());
    if (!copy) {
        std::fprintf(stderr, "copyTexture failed: %s\n",
                     copy.error().message.c_str());
        return false;
    }
    if (auto saved =
            renderer.saveTexture(copy->view(), "loom_texture_ops.ppm");
        !saved) {
        std::fprintf(stderr, "saveTexture failed: %s\n",
                     saved.error().message.c_str());
        return false;
    }
    std::printf("wrote loom_texture_ops.ppm\n");

    const std::array<glm::vec3, 4> positions = {
        glm::vec3{-0.9f, -0.9f, 0.0f},
        glm::vec3{0.9f, -0.9f, 0.0f},
        glm::vec3{0.9f, 0.9f, 0.0f},
        glm::vec3{-0.9f, 0.9f, 0.0f},
    };
    const std::array<glm::vec2, 4> texcoords = {
        glm::vec2{0.0f, 0.0f},
        glm::vec2{1.0f, 0.0f},
        glm::vec2{1.0f, 1.0f},
        glm::vec2{0.0f, 1.0f},
    };
    auto mesh = createQuadMesh(renderer, positions, texcoords);
    if (!mesh) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh.error().message.c_str());
        return false;
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/ops.vert.spv",
        .fragment_shader =
            std::string(LOOM_TEXTURE_DEMO_SHADER_DIR) + "/ops.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material.error().message.c_str());
        return false;
    }

    if (auto bound = material->get()->setTexture(0, copy->view());
        !bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return false;
    }

    target.texture = std::move(*copy);
    target.mesh = std::move(*mesh);
    target.material = std::move(*material);
    return true;
}

bool ensureMode(Mode mode, loom::Renderer& renderer,
                const SampleOptions& options,
                std::array<ModeResources, 4>& resources) {
    ModeResources& target = resources[static_cast<size_t>(mode)];
    if (target.ready) {
        return true;
    }

    bool ready = false;
    switch (mode) {
        case Mode::Basic:
            ready = setupBasic(renderer, options, target);
            break;
        case Mode::Custom:
            ready = setupCustom(renderer, options, target);
            break;
        case Mode::Array:
            ready = setupArray(renderer, options, target);
            break;
        case Mode::Ops:
            ready = setupOps(renderer, options, target);
            break;
    }
    target.ready = ready;
    return ready;
}

}  // namespace

int main(int argc, char** argv) {
    SampleOptions options;
    std::string mode_name = "basic";

    CLI::App app{"Loom texture_demo sample"};
    app.add_option("--frames", options.frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name,
                   "Mode: basic, custom, array, or ops")
        ->check(CLI::IsMember({"basic", "custom", "array", "ops"}));
    app.add_option("--texture", options.texture,
                   "Image/KTX file override for the active texture mode");
    app.add_option("--ground-texture", options.ground_texture,
                   "Wall image used by the ops clear/copy test");
    CLI11_PARSE(app, argc, argv);

    const auto initial_mode = parseMode(mode_name);
    if (!initial_mode) {
        std::fprintf(stderr, "invalid mode '%s'\n", mode_name.c_str());
        return 2;
    }
    Mode current_mode = *initial_mode;

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Texture Demo",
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

    std::array<ModeResources, 4> resources;
    if (!ensureMode(current_mode, renderer, options, resources)) {
        return 1;
    }
    std::printf("mode: %s (1=basic, 2=custom, 3=array, 4=ops)\n",
                modeName(current_mode));

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    int rendered = 0;
    while (window.isOpen() &&
           (options.frames == 0 || rendered < options.frames)) {
        window.pollEvents();

        std::optional<Mode> requested;
        if (window.keyState(loom::Key::Num1).pressed) {
            requested = Mode::Basic;
        } else if (window.keyState(loom::Key::Num2).pressed) {
            requested = Mode::Custom;
        } else if (window.keyState(loom::Key::Num3).pressed) {
            requested = Mode::Array;
        } else if (window.keyState(loom::Key::Num4).pressed) {
            requested = Mode::Ops;
        }
        if (requested && *requested != current_mode) {
            if (ensureMode(*requested, renderer, options, resources)) {
                current_mode = *requested;
                std::printf("mode: %s\n", modeName(current_mode));
            } else {
                std::fprintf(stderr, "failed to switch to %s mode\n",
                             modeName(*requested));
            }
        }

        const loom::FrameContext context = renderer.beginFrame();
        if (!context) {
            continue;
        }

        ModeResources& active = resources[static_cast<size_t>(current_mode)];
        if (!active.ready) {
            std::fprintf(stderr, "no resources for %s mode\n",
                         modeName(current_mode));
            renderer.endFrame();
            return 1;
        }

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        auto written = active.material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        if (!written) {
            std::fprintf(stderr, "setUniform failed: %s\n",
                         written.error().message.c_str());
            renderer.endFrame();
            return 1;
        }

        const float time = context.frameParams().time_seconds;
        glm::mat4 world(1.0f);
        switch (current_mode) {
            case Mode::Basic:
                world = glm::rotate(glm::mat4(1.0f), time * 0.5f,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                break;
            case Mode::Custom:
                world = glm::rotate(glm::mat4(1.0f), time * 0.35f,
                                    glm::vec3(0.0f, 0.0f, 1.0f));
                break;
            case Mode::Array:
            case Mode::Ops:
                world = glm::rotate(glm::mat4(1.0f), time * 0.25f,
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                break;
        }

        renderer.draw(active.mesh, active.material, world);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
