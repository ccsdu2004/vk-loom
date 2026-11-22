#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_PBR_DEMO_SHADER_DIR
#define LOOM_PBR_DEMO_SHADER_DIR "shaders"
#endif

#ifndef LOOM_DATA_DIR
#define LOOM_DATA_DIR "data"
#endif

namespace {

constexpr float kPi = 3.14159265359f;

loom::MeshData makeSphere(uint32_t stacks, uint32_t slices,
                          float radius) {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    positions.reserve((stacks + 1) * (slices + 1));
    normals.reserve((stacks + 1) * (slices + 1));

    for (uint32_t stack = 0; stack <= stacks; ++stack) {
        const float phi =
            kPi * static_cast<float>(stack) / static_cast<float>(stacks);
        for (uint32_t slice = 0; slice <= slices; ++slice) {
            const float theta =
                2.0f * kPi * static_cast<float>(slice) /
                static_cast<float>(slices);
            const glm::vec3 normal(
                std::sin(phi) * std::cos(theta), std::cos(phi),
                std::sin(phi) * std::sin(theta));
            normals.push_back(normal);
            positions.push_back(normal * radius);
        }
    }

    std::vector<uint32_t> indices;
    indices.reserve(stacks * slices * 6);
    for (uint32_t stack = 0; stack < stacks; ++stack) {
        for (uint32_t slice = 0; slice < slices; ++slice) {
            const uint32_t a = stack * (slices + 1) + slice;
            const uint32_t b = a + slices + 1;
            const uint32_t c = b + 1;
            const uint32_t d = a + 1;
            const uint32_t quad[6] = {a, c, b, a, d, c};
            indices.insert(indices.end(), quad, quad + 6);
        }
    }

    loom::MeshData mesh = loom::mesh_data::fromPositionsNormals(
        std::span<const glm::vec3>(positions),
        std::span<const glm::vec3>(normals));
    mesh.indices = std::move(indices);
    return mesh;
}

struct MaterialSpec {
    glm::vec3 base_color;
    float     metallic;
    float     roughness;
};

enum class Mode {
    Direct,
    Ibl,
};

const char* modeName(Mode mode) {
    return mode == Mode::Ibl ? "ibl" : "direct";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "direct") {
        mode = Mode::Direct;
        return true;
    }
    if (value == "ibl") {
        mode = Mode::Ibl;
        return true;
    }
    return false;
}

std::string shaderPath(const char* name) {
    return std::string(LOOM_PBR_DEMO_SHADER_DIR) + "/" + name;
}

std::string joinPath(const std::string& directory, const char* name) {
    if (directory.empty()) {
        return name;
    }
    const char last = directory.back();
    if (last == '/' || last == '\\') {
        return directory + name;
    }
    return directory + "/" + name;
}

struct EnvironmentAssets {
    loom::TextureOwner texture;
    loom::SamplerDesc  sampler;
    bool               available = false;
};

EnvironmentAssets loadEnvironment(loom::Renderer& renderer,
                                  const std::string& faces_directory) {
    const char* const face_names[6] = {
        "posx.jpg", "negx.jpg", "posy.jpg",
        "negy.jpg", "posz.jpg", "negz.jpg",
    };

    EnvironmentAssets assets;
    loom::TextureImage image;
    for (int face = 0; face < 6; ++face) {
        auto imported = loom::importTexture(
            joinPath(faces_directory, face_names[face]));
        if (!imported) {
            std::fprintf(stderr, "IBL environment unavailable: %s\n",
                         imported.error().message.c_str());
            return assets;
        }
        if (face == 0) {
            image.desc = imported->desc;
            image.desc.array_layers = 6;
            image.desc.mip_levels = 6;
        } else if (imported->desc.width != image.desc.width ||
                   imported->desc.height != image.desc.height ||
                   imported->desc.format != image.desc.format) {
            std::fprintf(stderr,
                         "IBL environment unavailable: cubemap faces have "
                         "mismatched formats\n");
            return assets;
        }
        image.pixels.insert(image.pixels.end(), imported->pixels.begin(),
                            imported->pixels.end());
    }

    auto created = renderer.createTexture(
        image.desc, std::span<const std::byte>(image.pixels));
    if (!created) {
        std::fprintf(stderr, "IBL environment unavailable: %s\n",
                     created.error().message.c_str());
        return assets;
    }
    assets.texture = std::move(*created);

    assets.sampler.min_filter = loom::FilterMode::Linear;
    assets.sampler.mag_filter = loom::FilterMode::Linear;
    assets.sampler.mipmap_mode = loom::MipmapMode::Linear;
    assets.sampler.address_u = loom::AddressMode::ClampToEdge;
    assets.sampler.address_v = loom::AddressMode::ClampToEdge;
    assets.sampler.max_lod =
        static_cast<float>(image.desc.mip_levels - 1);
    assets.available = true;
    return assets;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string initial_mode = "ibl";
    std::string faces_directory =
        std::string(LOOM_DATA_DIR) + "/images/skansen";

    CLI::App app{"Loom pbr_demo sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", initial_mode,
                   "Initial lighting mode: direct or ibl");
    app.add_option("--faces", faces_directory,
                   "Directory containing the six cubemap faces "
                   "(posx.jpg ... negz.jpg)");
    CLI11_PARSE(app, argc, argv);

    Mode requested_mode = Mode::Ibl;
    if (!parseMode(initial_mode, requested_mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using ibl\n",
                     initial_mode.c_str());
        requested_mode = Mode::Ibl;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: PBR Demo",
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

    auto sphere_result = renderer.createMesh(makeSphere(32, 64, 0.9f));
    if (!sphere_result) {
        std::fprintf(stderr, "createMesh (sphere) failed: %s\n",
                     sphere_result.error().message.c_str());
        return 1;
    }
    auto sphere = std::move(*sphere_result);

    auto cube_result = renderer.createMesh(*loom::geometry::makeCube(loom::geometry::CubeOptions{}));
    if (!cube_result) {
        std::fprintf(stderr, "createMesh (cube) failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    auto background_mesh_result =
        renderer.createMesh(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{}));
    if (!background_mesh_result) {
        std::fprintf(stderr, "createMesh (background) failed: %s\n",
                     background_mesh_result.error().message.c_str());
        return 1;
    }
    auto background_mesh = std::move(*background_mesh_result);

    EnvironmentAssets environment =
        loadEnvironment(renderer, faces_directory);

    const auto create_pbr_material =
        [&](const MaterialSpec& spec,
            bool use_ibl) -> loom::MaterialOwner {
        loom::MaterialDesc desc;
        desc.vertex_shader = shaderPath("pbr.vert.spv");
        desc.fragment_shader = use_ibl
                                   ? shaderPath("pbr_ibl.frag.spv")
                                   : shaderPath("pbr_direct.frag.spv");
        desc.uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<uint32_t>(sizeof(glm::vec4))},
            {5, static_cast<uint32_t>(sizeof(glm::vec4))},
        };
        if (use_ibl) {
            desc.image_views = {{0, 1, environment.sampler}};
        }
        desc.requires_depth = true;
        desc.cull_mode = loom::CullMode::Back;

        auto created = renderer.createMaterial(std::move(desc));
        if (!created) {
            return loom::MaterialOwner{};
        }
        const glm::vec4 base_metallic(spec.base_color, spec.metallic);
        const glm::vec4 roughness(spec.roughness, 0.0f, 0.0f, 0.0f);
        const std::span<const glm::vec4> base_span(&base_metallic, 1);
        const std::span<const glm::vec4> rough_span(&roughness, 1);
        (void)created->get()->setUniform(3, std::as_bytes(base_span));
        (void)created->get()->setUniform(4, std::as_bytes(rough_span));
        if (use_ibl) {
            (void)created->get()->setTexture(0, environment.texture.view());
        }
        return std::move(*created);
    };

    struct SphereItem {
        glm::vec3           position;
        MaterialSpec        spec;
        loom::MaterialOwner direct_material;
        loom::MaterialOwner ibl_material;
    };
    std::vector<SphereItem> spheres;
    spheres.reserve(5);
    spheres.push_back(
        SphereItem{{-4.0f, 0.9f, 0.0f}, {{0.9f, 0.22f, 0.18f}, 0.0f, 0.08f}});
    spheres.push_back(
        SphereItem{{-2.0f, 0.9f, 0.0f}, {{0.2f, 0.75f, 0.32f}, 0.0f, 0.35f}});
    spheres.push_back(
        SphereItem{{0.0f, 0.9f, 0.0f}, {{0.18f, 0.42f, 0.95f}, 0.0f, 0.75f}});
    spheres.push_back(
        SphereItem{{2.0f, 0.9f, 0.0f}, {{1.0f, 0.68f, 0.22f}, 1.0f, 0.2f}});
    spheres.push_back(
        SphereItem{{4.0f, 0.9f, 0.0f}, {{0.82f, 0.85f, 0.9f}, 1.0f, 0.55f}});

    const MaterialSpec ground_spec{{0.16f, 0.17f, 0.2f}, 0.0f, 0.85f};

    for (SphereItem& item : spheres) {
        item.direct_material = create_pbr_material(item.spec, false);
        if (!item.direct_material) {
            std::fprintf(stderr, "createMaterial (direct) failed\n");
            return 1;
        }
    }
    auto ground_direct = create_pbr_material(ground_spec, false);
    if (!ground_direct) {
        std::fprintf(stderr, "createMaterial (direct ground) failed\n");
        return 1;
    }

    bool ibl_available = environment.available;

    auto background_material = [&]() -> loom::MaterialOwner {
        if (!ibl_available) {
            return loom::MaterialOwner{};
        }
        loom::MaterialDesc desc;
        desc.vertex_shader = shaderPath("environment.vert.spv");
        desc.fragment_shader = shaderPath("environment.frag.spv");
        desc.uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))}};
        desc.image_views = {{0, 1, environment.sampler}};
        desc.depth_test = false;
        desc.depth_write = false;
        desc.cull_mode = loom::CullMode::None;

        auto created = renderer.createMaterial(std::move(desc));
        if (!created) {
            std::fprintf(stderr,
                         "IBL background unavailable: %s\n",
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        (void)created->get()->setTexture(0, environment.texture.view());
        return std::move(*created);
    }();
    if (!background_material) {
        ibl_available = false;
    }

    if (ibl_available) {
        for (SphereItem& item : spheres) {
            item.ibl_material = create_pbr_material(item.spec, true);
            if (!item.ibl_material) {
                std::fprintf(stderr,
                             "IBL material unavailable; staying in direct "
                             "mode\n");
                ibl_available = false;
                break;
            }
        }
    }
    auto ground_ibl = [&]() -> loom::MaterialOwner {
        if (!ibl_available) {
            return loom::MaterialOwner{};
        }
        auto created = create_pbr_material(ground_spec, true);
        if (!created) {
            std::fprintf(stderr,
                         "IBL material unavailable; staying in direct mode\n");
            ibl_available = false;
            return loom::MaterialOwner{};
        }
        return created;
    }();

    bool use_ibl = requested_mode == Mode::Ibl && ibl_available;
    if (requested_mode == Mode::Ibl && !ibl_available) {
        std::fprintf(stderr,
                     "IBL mode unavailable; falling back to direct lighting\n");
    }

    std::printf("mode: %s (I toggles IBL/background)\n",
                modeName(use_ibl ? Mode::Ibl : Mode::Direct));

    renderer.graph().clear();
    renderer.graph().addPass("environment", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                if (!use_ibl || !background_material) {
                    return;
                }
                const loom::Mesh& mesh = *background_mesh.get();
                command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
                command_buffer.bindMaterial(background_material.view(),
                                            mesh.vertexLayout());
                command_buffer.draw(3);
            });
    });

    const auto update_material = [](loom::MaterialHandle material,
                                    const glm::mat4& view_projection,
                                    const glm::vec4& camera_position) {
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        const std::span<const glm::vec4> camera_span(&camera_position, 1);
        if (!material) {
            return;
        }
        (void)material.get()->setUniform(2,
                                         std::as_bytes(view_projection_span));
        (void)material.get()->setUniform(5, std::as_bytes(camera_span));
    };

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::I).pressed) {
                if (use_ibl) {
                    use_ibl = false;
                    std::printf("mode: direct\n");
                } else if (ibl_available) {
                    use_ibl = true;
                    std::printf("mode: ibl\n");
                } else {
                    std::printf("IBL unavailable; staying in direct mode\n");
                }
            }

            const float time = context.frameParams().time_seconds;
            const float orbit = 0.16f * std::sin(time * 0.22f);
            loom::Camera camera;
            camera.setPerspective(
                46.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 8.5f, 2.8f,
                          std::cos(orbit) * 8.5f),
                glm::vec3(0.0f, 0.8f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const glm::vec4 camera_position(camera.position(), 1.0f);

            const glm::mat4 inverse_view_projection =
                glm::inverse(view_projection);
            if (background_material) {
                const std::span<const glm::mat4> inverse_vp_span(
                    &inverse_view_projection, 1);
                (void)background_material.get()->setUniform(
                    1, std::as_bytes(inverse_vp_span));
            }

            update_material(ground_direct.view(), view_projection,
                            camera_position);
            for (SphereItem& item : spheres) {
                update_material(item.direct_material.view(), view_projection,
                                camera_position);
            }
            if (ibl_available) {
                update_material(ground_ibl.view(), view_projection,
                                camera_position);
                for (SphereItem& item : spheres) {
                    update_material(item.ibl_material.view(), view_projection,
                                    camera_position);
                }
            }

            glm::mat4 ground =
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.05f, 0.0f));
            ground = glm::scale(ground, glm::vec3(20.0f, 0.1f, 20.0f));
            const loom::MaterialHandle ground_material =
                use_ibl && ground_ibl ? ground_ibl.view()
                                      : ground_direct.view();
            renderer.draw(cube, ground_material, ground);

            for (const SphereItem& item : spheres) {
                const glm::mat4 world = glm::translate(
                    glm::mat4(1.0f), item.position);
                const loom::MaterialHandle material =
                    use_ibl && item.ibl_material ? item.ibl_material.view()
                                                 : item.direct_material.view();
                renderer.draw(sphere, material, world);
            }
            return true;
        });
}
