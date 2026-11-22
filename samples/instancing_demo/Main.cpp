#include <loom/Loom.h>
#include <loom/LoomImport.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include "../common/FrameLoop.h"

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef LOOM_INSTANCING_DEMO_SHADER_DIR
#define LOOM_INSTANCING_DEMO_SHADER_DIR "shaders"
#endif

#ifndef LOOM_DATA_DIR
#define LOOM_DATA_DIR "data"
#endif

namespace {

enum class Mode {
    Cubes,
    Billboards,
};

struct BillboardInstance {
    glm::vec4 center_size;
    glm::vec4 color;
};

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string mode_name = "cubes";
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/smile.png";

    CLI::App app{"Loom instancing + billboard sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", mode_name,
                   "Initial scene: cubes or billboards")
        ->check(CLI::IsMember({"cubes", "billboards"}));
    app.add_option("--texture", texture_path, "Billboard sprite texture path");
    CLI11_PARSE(app, argc, argv);

    Mode mode = mode_name == "billboards" ? Mode::Billboards : Mode::Cubes;

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Instancing + Billboard",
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
    camera.setPerspective(
        45.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 2.0f, 8.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto cube_mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!cube_mesh_result) {
        std::fprintf(stderr, "createMesh(cube) failed: %s\n",
                     cube_mesh_result.error().message.c_str());
        return 1;
    }
    auto cube_mesh = std::move(*cube_mesh_result);

    loom::geometry::PrimitiveOptions quad_options;
    quad_options.type = loom::geometry::PrimitiveType::Plane;
    quad_options.width = 1.0f;
    quad_options.depth = 1.0f;
    quad_options.with_normals = false;
    quad_options.with_texcoords = true;
    auto quad_mesh_result =
        renderer.createMesh(loom::geometry::makePrimitive(quad_options));
    if (!quad_mesh_result) {
        std::fprintf(stderr, "createMesh(plane) failed: %s\n",
                     quad_mesh_result.error().message.c_str());
        return 1;
    }
    auto quad_mesh = std::move(*quad_mesh_result);

    loom::VertexLayout cube_instance_layout;
    cube_instance_layout.stride = static_cast<uint32_t>(sizeof(glm::mat4));
    cube_instance_layout.input_rate = loom::VertexInputRate::PerInstance;
    cube_instance_layout.attributes = {
        {3, loom::VertexFormat::FLOAT4, 0},
        {4, loom::VertexFormat::FLOAT4, 16},
        {5, loom::VertexFormat::FLOAT4, 32},
        {6, loom::VertexFormat::FLOAT4, 48},
    };

    auto cube_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_INSTANCING_DEMO_SHADER_DIR) + "/instance.vert.spv",
        .fragment_shader =
            std::string(LOOM_INSTANCING_DEMO_SHADER_DIR) + "/instance.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .instance_layout = cube_instance_layout,
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!cube_material_result) {
        std::fprintf(stderr, "createMaterial(cube) failed: %s\n",
                     cube_material_result.error().message.c_str());
        return 1;
    }
    auto cube_material = std::move(*cube_material_result);

    loom::VertexLayout billboard_instance_layout;
    billboard_instance_layout.stride = sizeof(BillboardInstance);
    billboard_instance_layout.input_rate = loom::VertexInputRate::PerInstance;
    billboard_instance_layout.attributes = {
        {3, loom::VertexFormat::FLOAT4, 0},
        {4, loom::VertexFormat::FLOAT4, 16},
    };

    auto billboard_material_result =
        renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = std::string(LOOM_INSTANCING_DEMO_SHADER_DIR) +
                             "/billboard.vert.spv",
            .fragment_shader = std::string(LOOM_INSTANCING_DEMO_SHADER_DIR) +
                               "/billboard.frag.spv",
            .uniform_buffers = {
                {1, static_cast<uint32_t>(sizeof(glm::mat4))},
                {2, static_cast<uint32_t>(sizeof(glm::mat4))},
                {3, static_cast<uint32_t>(2 * sizeof(glm::vec4))}},
            .image_views = {{0, 1, loom::SamplerDesc{}}},
            .instance_layout = billboard_instance_layout,
            .requires_depth = true,
            .depth_write = false,
            .blend_mode = loom::BlendMode::AlphaBlend,
            .cull_mode = loom::CullMode::None,
        });
    if (!billboard_material_result) {
        std::fprintf(stderr, "createMaterial(billboard) failed: %s\n",
                     billboard_material_result.error().message.c_str());
        return 1;
    }
    auto billboard_material = std::move(*billboard_material_result);

    auto texture_result = loom::importTexture(texture_path);
    if (!texture_result) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto sprite_texture =
        renderer.createTexture(texture_result->desc, texture_result->pixels);
    if (!sprite_texture) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     sprite_texture.error().message.c_str());
        return 1;
    }
    auto texture_binding =
        billboard_material.get()->setTexture(0, sprite_texture->view());
    if (!texture_binding) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     texture_binding.error().message.c_str());
        return 1;
    }

    constexpr int kGridWidth = 6;
    constexpr int kGridDepth = 6;
    std::vector<glm::mat4> cube_instances;
    cube_instances.reserve(kGridWidth * kGridDepth);
    for (int z = 0; z < kGridDepth; ++z) {
        for (int x = 0; x < kGridWidth; ++x) {
            glm::mat4 transform = glm::translate(
                glm::mat4(1.0f),
                glm::vec3((x - (kGridWidth - 1) * 0.5f) * 0.9f, 0.0f,
                          (z - (kGridDepth - 1) * 0.5f) * 0.9f));
            transform = glm::scale(transform, glm::vec3(0.55f));
            cube_instances.push_back(transform);
        }
    }

    auto cube_instance_buffer = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = cube_instances.size() * sizeof(glm::mat4),
        },
        std::as_bytes(std::span<const glm::mat4>(cube_instances)));
    if (!cube_instance_buffer) {
        std::fprintf(stderr, "createBuffer(cube instances) failed: %s\n",
                     cube_instance_buffer.error().message.c_str());
        return 1;
    }

    std::vector<BillboardInstance> billboard_instances;
    billboard_instances.reserve(28);
    const std::vector<glm::vec4> colors = {
        glm::vec4(1.0f, 0.45f, 0.2f, 1.0f),
        glm::vec4(0.25f, 0.65f, 1.0f, 1.0f),
        glm::vec4(0.45f, 1.0f, 0.55f, 1.0f),
        glm::vec4(1.0f, 0.35f, 0.8f, 1.0f),
    };
    for (int z = -2; z <= 2; ++z) {
        for (int x = -3; x <= 3; ++x) {
            const float y =
                1.0f + 0.35f * std::sin(static_cast<float>(x + z) * 0.9f);
            billboard_instances.push_back(BillboardInstance{
                glm::vec4(static_cast<float>(x) * 1.25f, y,
                          static_cast<float>(z) * 1.1f,
                          0.85f + 0.1f * static_cast<float>((x + z) & 1)),
                colors[static_cast<size_t>((x + z + 8) % 4)]});
        }
    }

    auto billboard_instance_buffer = renderer.createBuffer(
        loom::BufferDesc{.size_bytes = billboard_instances.size() *
                                       sizeof(BillboardInstance)},
        std::as_bytes(
            std::span<const BillboardInstance>(billboard_instances)));
    if (!billboard_instance_buffer) {
        std::fprintf(
            stderr, "createBuffer(billboard instances) failed: %s\n",
            billboard_instance_buffer.error().message.c_str());
        return 1;
    }

    return loom::samples::runFrameLoop(
        window, renderer, frames,
        [&](const loom::FrameContext& context) {
            if (window.keyState(loom::Key::Num1).pressed) {
                mode = Mode::Cubes;
            }
            if (window.keyState(loom::Key::Num2).pressed) {
                mode = Mode::Billboards;
            }

            const float time = context.frameParams().time_seconds;
            const float orbit = 0.24f * std::sin(time * 0.25f);
            camera.setPerspective(
                45.0f,
                static_cast<float>(window.width()) / window.height(), 0.1f,
                100.0f);
            camera.lookAt(
                glm::vec3(std::sin(orbit) * 8.0f, 2.0f,
                          std::cos(orbit) * 8.0f),
                glm::vec3(0.0f, 1.0f, 0.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));

            const glm::mat4 view_projection = camera.viewProjection();
            const std::span<const glm::mat4> vp_span(&view_projection, 1);
            auto cube_vp = cube_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            if (!cube_vp) {
                std::fprintf(stderr, "cube setUniform(view_projection) failed: "
                                     "%s\n",
                             cube_vp.error().message.c_str());
                return false;
            }
            auto billboard_vp = billboard_material.get()->setUniform(
                2, std::as_bytes(vp_span));
            if (!billboard_vp) {
                std::fprintf(
                    stderr,
                    "billboard setUniform(view_projection) failed: %s\n",
                    billboard_vp.error().message.c_str());
                return false;
            }

            const glm::mat4 view = camera.view();
            const std::array<glm::vec4, 2> basis = {
                glm::vec4(view[0][0], view[1][0], view[2][0], 0.0f),
                glm::vec4(view[0][1], view[1][1], view[2][1], 0.0f),
            };
            const std::span<const glm::vec4> basis_span(basis.data(), 2);
            auto billboard_basis = billboard_material.get()->setUniform(
                3, std::as_bytes(basis_span));
            if (!billboard_basis) {
                std::fprintf(
                    stderr, "billboard setUniform(camera_basis) failed: %s\n",
                    billboard_basis.error().message.c_str());
                return false;
            }

            if (mode == Mode::Cubes) {
                const glm::mat4 world = glm::rotate(
                    glm::mat4(1.0f), time * 0.3f, glm::vec3(0.0f, 1.0f, 0.0f));
                const std::span<const glm::mat4> world_span(&world, 1);
                auto cube_world = cube_material.get()->setUniform(
                    1, std::as_bytes(world_span));
                if (!cube_world) {
                    std::fprintf(stderr,
                                 "cube setUniform(world) failed: %s\n",
                                 cube_world.error().message.c_str());
                    return false;
                }
                renderer.drawInstanced(
                    cube_mesh, cube_material, cube_instance_buffer->view(),
                    static_cast<uint32_t>(cube_instances.size()));
            } else {
                renderer.drawInstanced(
                    quad_mesh, billboard_material,
                    billboard_instance_buffer->view(),
                    static_cast<uint32_t>(billboard_instances.size()));
            }
            return true;
        });
}
